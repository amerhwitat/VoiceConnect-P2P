#include "store.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "util.h"

namespace vc {

std::string Account::shortGuidOf(const std::string& guid) { return shortGuid(guid); }

bool Store::load(std::string* error) {
    ensureDir(dir());

    Json accts = readJson(accountsPath());
    accounts.clear();
    if (accts.has("accounts")) {
        for (const auto& e : accts["accounts"].elements()) accounts.push_back(Account::fromJson(e));
    }
    active_guid = accts.getString("active");

    if (accounts.empty()) {
        Json prof = readJson(joinPath(dir(), "profile.json"));
        std::string legacyGuid = prof.getString("guid");
        if (!legacyGuid.empty()) {
            Account a;
            a.guid = legacyGuid;
            a.nickname = prof.getString("nickname", "You");
            a.tag = shortGuid(a.guid);
            a.avatar_b64 = prof.getString("avatar");
            a.created = prof.getInt("created", nowSec());
            a.last_used = nowSec();
            accounts.push_back(a);
            active_guid = a.guid;
            saveAccounts();
        }
    }
    if (accounts.empty()) {
        createAccount("You");
        saveAccounts();
    }
    if (active_guid.empty() || !findAccount(active_guid)) active_guid = accounts.front().guid;

    Json st = readJson(settingsPath());
    if (st.isObject()) settings = Settings::fromJson(st);

    Json ct = readJson(contactsPath());
    contacts.clear();
    if (ct.has("contacts")) {
        for (const auto& e : ct["contacts"].elements()) contacts.push_back(Contact::fromJson(e));
    } else if (ct.isArray()) {
        for (const auto& e : ct.elements()) contacts.push_back(Contact::fromJson(e));
    }

    peer_cache_.clear();
    if (settings.remember_peers) {
        const Json cached = readJson(peerCachePath());
        if (cached.has("peers")) {
            for (const auto& e : cached["peers"].elements()) {
                Peer p;
                p.guid = e.getString("guid");
                p.nickname = e.getString("nickname");
                p.ip = e.getString("ip");
                p.voice_port = static_cast<uint16_t>(e.getInt("voice_port"));
                p.presence_port = static_cast<uint16_t>(e.getInt("presence_port"));
                p.lobby_id = static_cast<uint32_t>(e.getInt("lobby_id"));
                p.last_seen_ms = static_cast<uint64_t>(std::max<int64_t>(0, e.getInt("last_seen_ms")));
                p.online = false;
                if (!p.guid.empty() && !p.ip.empty() && peer_cache_.size() < 512)
                    peer_cache_.push_back(std::move(p));
            }
        }
    }

    const Json modelRoot = readJson(smartModelPath());
    {
        std::lock_guard<std::mutex> lock(smart_profile_mutex_);
        smart_profile_.chat_sent = static_cast<uint64_t>(std::max<int64_t>(0, modelRoot.getInt("chat_sent")));
        smart_profile_.calls_started = static_cast<uint64_t>(std::max<int64_t>(0, modelRoot.getInt("calls_started")));
        smart_profile_.rooms_hosted = static_cast<uint64_t>(std::max<int64_t>(0, modelRoot.getInt("rooms_hosted")));
        smart_profile_.updated = modelRoot.getInt("updated");
        const std::string serializedModel = modelRoot.getString("rnn");
        if (!serializedModel.empty()) smart_rnn_.deserialize(serializedModel);
    }

    Json discovery = readJson(discoveryCachePath());
    discovery_cache_ = DiscoveryCache::fromJson(discovery, error);
    if (error && !error->empty()) {
        // An invalid or old cache is discarded; contacts and account data remain intact.
        discovery_cache_ = DiscoveryCache{};
        error->clear();
    }
    discovery_cache_.pruneExpired(nowSec() * 1000);

    Json hist = readJson(historyPath());
    history.clear();
    if (hist.has("threads")) {
        for (const auto& t : hist["threads"].items()) {
            std::vector<ChatMessage> msgs;
            for (const auto& m : t.second.elements()) msgs.push_back(ChatMessage::fromJson(m));
            history[t.first] = std::move(msgs);
        }
    }
    if (error) error->clear();
    return true;
}

Json Store::readJson(const std::string& path) {
    std::string raw;
    if (!readFile(path, raw) || raw.empty()) return Json();
    std::string err;
    Json j = Json::parse(raw, &err);
    return j;
}

bool Store::writeJson(const std::string& path, const Json& j) { return writeFileAtomic(path, j.dump(2) + "\n"); }

bool Store::saveAccounts() {
    Json root = Json::object();
    Json arr = Json::array();
    for (const auto& a : accounts) arr.push(a.toJson());
    root.set("accounts", arr);
    root.set("active", active_guid);
    return writeJson(accountsPath(), root);
}

bool Store::saveSettings() { return writeJson(settingsPath(), settings.toJson()); }

bool Store::saveContacts() {
    Json root = Json::object();
    Json arr = Json::array();
    for (const auto& c : contacts) arr.push(c.toJson());
    root.set("version", 1);
    root.set("contacts", arr);
    return writeJson(contactsPath(), root);
}

bool Store::writePeerCacheLocked() {
    Json root = Json::object();
    root.set("version", 1);
    root.set("updated", nowSec());
    Json peers = Json::array();
    const size_t start = peer_cache_.size() > 512 ? peer_cache_.size() - 512 : 0;
    for (size_t i = start; i < peer_cache_.size(); ++i) {
        const Peer& p = peer_cache_[i];
        if (p.guid.empty() || p.ip.empty()) continue;
        Json item = Json::object();
        item.set("guid", p.guid);
        item.set("nickname", p.nickname);
        item.set("ip", p.ip);
        item.set("voice_port", p.voice_port);
        item.set("presence_port", p.presence_port);
        item.set("lobby_id", p.lobby_id);
        item.set("last_seen_ms", static_cast<int64_t>(p.last_seen_ms));
        peers.push(item);
    }
    root.set("peers", peers);
    return writeJson(peerCachePath(), root);
}

bool Store::rememberPeer(const Peer& peer, bool enabled) {
    if (!enabled || peer.guid.empty() || peer.ip.empty()) return false;
    std::lock_guard<std::mutex> lock(peer_cache_mutex_);
    auto it = std::find_if(peer_cache_.begin(), peer_cache_.end(),
        [&](const Peer& existing) { return existing.guid == peer.guid; });
    if (it == peer_cache_.end()) {
        if (peer_cache_.size() >= 512) peer_cache_.erase(peer_cache_.begin());
        Peer copy = peer;
        copy.online = false;
        copy.in_call = false;
        copy.last_seen_ms = nowMs();
        peer_cache_.push_back(std::move(copy));
    } else {
        const bool unchanged = it->ip == peer.ip && it->voice_port == peer.voice_port &&
            it->presence_port == peer.presence_port && it->nickname == peer.nickname &&
            nowMs() - it->last_seen_ms < 30000;
        if (unchanged) return true;
        it->ip = peer.ip;
        it->nickname = peer.nickname;
        it->voice_port = peer.voice_port;
        it->presence_port = peer.presence_port;
        it->lobby_id = peer.lobby_id;
        it->last_seen_ms = nowMs();
        it->online = false;
        it->in_call = false;
    }
    return writePeerCacheLocked();
}

std::vector<Peer> Store::peerCacheSnapshot(bool enabled) const {
    if (!enabled) return {};
    std::lock_guard<std::mutex> lock(peer_cache_mutex_);
    return peer_cache_;
}

bool Store::clearPeerCache() {
    std::lock_guard<std::mutex> lock(peer_cache_mutex_);
    peer_cache_.clear();
    return writePeerCacheLocked();
}

bool Store::observeSmartEvent(const std::string& event) {
    if (!settings.smart_learning_enabled) return false;
    std::lock_guard<std::mutex> lock(smart_profile_mutex_);
    int eventId = -1;
    if (event == "chat_sent") { ++smart_profile_.chat_sent; eventId = 0; }
    else if (event == "call_started") { ++smart_profile_.calls_started; eventId = 1; }
    else if (event == "room_hosted") { ++smart_profile_.rooms_hosted; eventId = 2; }
    else return false;
    smart_rnn_.observe(eventId);
    smart_profile_.updated = nowSec();
    Json root = Json::object();
    root.set("version", 1);
    root.set("updated", smart_profile_.updated);
    root.set("chat_sent", static_cast<int64_t>(smart_profile_.chat_sent));
    root.set("calls_started", static_cast<int64_t>(smart_profile_.calls_started));
    root.set("rooms_hosted", static_cast<int64_t>(smart_profile_.rooms_hosted));
    root.set("rnn", smart_rnn_.serialize());
    return writeJson(smartModelPath(), root);
}

bool Store::resetSmartModel() {
    std::lock_guard<std::mutex> lock(smart_profile_mutex_);
    smart_profile_ = SmartProfile{};
    Json root = Json::object();
    root.set("version", 1);
    root.set("updated", nowSec());
    root.set("chat_sent", 0);
    root.set("calls_started", 0);
    root.set("rooms_hosted", 0);
    smart_rnn_ = SmartRnn{};
    root.set("rnn", smart_rnn_.serialize());
    return writeJson(smartModelPath(), root);
}

SmartProfile Store::smartProfileSnapshot() const {
    std::lock_guard<std::mutex> lock(smart_profile_mutex_);
    return smart_profile_;
}

int Store::predictNextSmartEvent() const {
    std::lock_guard<std::mutex> lock(smart_profile_mutex_);
    return smart_rnn_.observations() < 2 ? -1 : smart_rnn_.predictNext();
}

bool Store::mergePeerDirectory(const std::string& responseJson, std::string* error) {
    std::vector<DiscoveredPeer> incoming;
    if (!RoomDirectoryClient::parsePeerDirectory(responseJson, incoming, error)) return false;
    std::lock_guard<std::mutex> lock(discovery_mutex_);
    for (const auto& peer : incoming) {
        auto it = std::find_if(discovery_cache_.peers.begin(), discovery_cache_.peers.end(),
            [&](const DiscoveredPeer& existing) { return existing.peer_id == peer.peer_id; });
        if (it == discovery_cache_.peers.end()) {
            discovery_cache_.peers.push_back(peer);
        } else {
            it->display_name = peer.display_name;
            if (!peer.endpoint.empty()) it->endpoint = peer.endpoint;
            it->has_location = peer.has_location;
            if (peer.has_location) { it->latitude = peer.latitude; it->longitude = peer.longitude; }
            else { it->latitude = 0.0; it->longitude = 0.0; }
            it->source = "authenticated-rendezvous";
            it->last_seen_at = std::max(it->last_seen_at, peer.last_seen_at);
            it->expires_at = std::max(it->expires_at, peer.expires_at);
            // Discovery must never upgrade a peer's trust state.
        }
    }
    if (discovery_cache_.peers.size() > 8192) {
        std::sort(discovery_cache_.peers.begin(), discovery_cache_.peers.end(),
            [](const DiscoveredPeer& a, const DiscoveredPeer& b) { return a.last_seen_at > b.last_seen_at; });
        discovery_cache_.peers.resize(8192);
    }
    discovery_cache_.pruneExpired(nowSec() * 1000);
    const bool saved = writeDiscoveryCacheLocked();
    if (!saved && error) *error = "failed to persist discovery cache";
    else if (error) error->clear();
    return saved;
}

bool Store::mergeRoomDirectory(const std::string& responseJson, std::string* error) {
    std::vector<DiscoveredRoom> incoming;
    if (!RoomDirectoryClient::parseDirectory(responseJson, incoming, error)) return false;
    std::lock_guard<std::mutex> lock(discovery_mutex_);
    for (const auto& room : incoming) {
        auto it = std::find_if(discovery_cache_.rooms.begin(), discovery_cache_.rooms.end(),
            [&](const DiscoveredRoom& existing) { return existing.room_id == room.room_id; });
        if (it == discovery_cache_.rooms.end()) {
            discovery_cache_.rooms.push_back(room);
        } else {
            it->peer_count = room.peer_count;
            it->updated_at = std::max(it->updated_at, room.updated_at);
            it->last_seen_at = std::max(it->last_seen_at, room.last_seen_at);
            it->expires_at = std::max(it->expires_at, room.expires_at);
        }
    }
    if (discovery_cache_.rooms.size() > 4096) {
        std::sort(discovery_cache_.rooms.begin(), discovery_cache_.rooms.end(),
            [](const DiscoveredRoom& a, const DiscoveredRoom& b) { return a.last_seen_at > b.last_seen_at; });
        discovery_cache_.rooms.resize(4096);
    }
    discovery_cache_.pruneExpired(nowSec() * 1000);
    const bool saved = writeDiscoveryCacheLocked();
    if (!saved && error) *error = "failed to persist discovery cache";
    else if (error) error->clear();
    return saved;
}

bool Store::saveDiscoveryCache() {
    std::lock_guard<std::mutex> lock(discovery_mutex_);
    return writeDiscoveryCacheLocked();
}

bool Store::writeDiscoveryCacheLocked() {
    discovery_cache_.updated_at = nowSec() * 1000;
    return writeJson(discoveryCachePath(), discovery_cache_.toJson());
}

DiscoveryCache Store::discoveryCacheSnapshot() const {
    std::lock_guard<std::mutex> lock(discovery_mutex_);
    return discovery_cache_;
}

bool Store::rememberDiscoveredPeer(const DiscoveredPeer& peer) {
    if (peer.peer_id.empty() || peer.peer_id.size() > 64 || peer.expires_at <= peer.last_seen_at ||
        (peer.source != "lan" && peer.source != "configured-peer" &&
         peer.source != "authenticated-rendezvous" && peer.source != "user-import")) return false;
    for (unsigned char ch : peer.peer_id) {
        if (!(std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.')) return false;
    }
    std::lock_guard<std::mutex> lock(discovery_mutex_);
    auto it = std::find_if(discovery_cache_.peers.begin(), discovery_cache_.peers.end(),
        [&](const DiscoveredPeer& existing) { return existing.peer_id == peer.peer_id; });
    bool changed = false;
    if (it == discovery_cache_.peers.end()) {
        if (discovery_cache_.peers.size() >= 8192) {
            auto oldest = std::min_element(discovery_cache_.peers.begin(), discovery_cache_.peers.end(),
                [](const DiscoveredPeer& a, const DiscoveredPeer& b) { return a.last_seen_at < b.last_seen_at; });
            if (oldest != discovery_cache_.peers.end()) discovery_cache_.peers.erase(oldest);
        }
        DiscoveredPeer pending = peer;
        pending.trust = DiscoveryTrust::Pending;
        discovery_cache_.peers.push_back(std::move(pending));
        changed = true;
    } else if (peer.last_seen_at - it->last_seen_at >= 60000 || it->endpoint != peer.endpoint || it->display_name != peer.display_name ||
               (peer.has_location != it->has_location || (peer.has_location && (it->latitude != peer.latitude || it->longitude != peer.longitude)))) {
        it->display_name = peer.display_name.empty() ? it->display_name : peer.display_name;
        it->endpoint = peer.endpoint;
        it->has_location = peer.has_location;
        if (peer.has_location) { it->latitude = peer.latitude; it->longitude = peer.longitude; }
        else { it->latitude = 0.0; it->longitude = 0.0; }
        it->source = peer.source;
        it->last_seen_at = peer.last_seen_at;
        it->expires_at = peer.expires_at;
        changed = true;
    }
    return !changed || writeDiscoveryCacheLocked();
}

bool Store::saveHistory() {
    Json root = Json::object();
    Json threads = Json::object();
    for (const auto& t : history) {
        Json arr = Json::array();
        size_t start = t.second.size() > 400 ? t.second.size() - 400 : 0;
        for (size_t i = start; i < t.second.size(); ++i) arr.push(t.second[i].toJson());
        threads.set(t.first, arr);
    }
    root.set("threads", threads);
    return writeJson(historyPath(), root);
}

Account* Store::activeAccount() { return findAccount(active_guid); }

Account* Store::findAccount(const std::string& guid) {
    for (auto& a : accounts)
        if (a.guid == guid) return &a;
    return nullptr;
}

Account& Store::createAccount(const std::string& nickname, const std::string& avatarPng) {
    Account a;
    a.guid = makeGuid();
    a.tag = shortGuid(a.guid);
    a.nickname = nickname.empty() ? "You" : nickname;
    a.avatar_b64 = avatarPng;
    a.created = nowSec();
    a.last_used = a.created;
    accounts.push_back(a);
    active_guid = a.guid;
    saveAccounts();
    return accounts.back();
}

bool Store::selectAccount(const std::string& guid) {
    Account* a = findAccount(guid);
    if (!a) return false;
    active_guid = guid;
    a->last_used = nowSec();
    saveAccounts();
    return true;
}

void Store::touchActive() {
    if (Account* a = activeAccount()) {
        a->last_used = nowSec();
    }
}

Contact* Store::findContact(const std::string& guid) {
    for (auto& c : contacts)
        if (c.guid == guid) return &c;
    return nullptr;
}

const Contact* Store::findContact(const std::string& guid) const {
    for (const auto& c : contacts)
        if (c.guid == guid) return &c;
    return nullptr;
}

Contact& Store::upsertContact(const Contact& c) {
    if (Contact* existing = findContact(c.guid)) {
        if (!c.nickname.empty()) existing->nickname = c.nickname;
        if (!c.avatar_b64.empty()) existing->avatar_b64 = c.avatar_b64;
        if (!c.ip.empty()) existing->ip = c.ip;
        if (c.voice_port) existing->voice_port = c.voice_port;
        if (c.presence_port) existing->presence_port = c.presence_port;
        if (!c.note.empty()) existing->note = c.note;
        existing->last_seen = std::max(existing->last_seen, c.last_seen);
        existing->favorite = existing->favorite || c.favorite;
        existing->trusted = existing->trusted || c.trusted;
        saveContacts();
        return *existing;
    }
    Contact copy = c;
    if (copy.added == 0) copy.added = nowSec();
    if (copy.last_seen == 0) copy.last_seen = nowSec();
    contacts.push_back(copy);
    saveContacts();
    return contacts.back();
}

bool Store::removeContact(const std::string& guid) {
    auto it = std::remove_if(contacts.begin(), contacts.end(), [&](const Contact& c) { return c.guid == guid; });
    if (it == contacts.end()) return false;
    contacts.erase(it, contacts.end());
    saveContacts();
    return true;
}

std::string Store::exportContacts() const {
    Json root = Json::object();
    root.set("version", 1);
    root.set("exported", nowSec());
    Json arr = Json::array();
    for (const auto& c : contacts) arr.push(c.toJson());
    root.set("contacts", arr);
    return root.dump(2);
}

int Store::importContacts(const std::string& json, std::string* error) {
    std::string err;
    Json root = Json::parse(json, &err);
    if (!err.empty()) {
        if (error) *error = err;
        return 0;
    }
    const Json* list = nullptr;
    if (root.isArray()) list = &root;
    else if (root.has("contacts")) list = &root["contacts"];
    if (!list) {
        if (error) *error = "no contacts array";
        return 0;
    }
    int added = 0;
    for (const auto& e : list->elements()) {
        Contact c = Contact::fromJson(e);
        if (c.guid.empty() || c.guid == active_guid) continue;
        if (!findContact(c.guid)) ++added;
        upsertContact(c);
    }
    return added;
}

void Store::appendMessage(const ChatMessage& m) {
    auto& thread = history[m.to];
    thread.push_back(m);
    if (thread.size() > 500) thread.erase(thread.begin(), thread.begin() + (thread.size() - 500));
    saveHistory();
}

std::string Store::dir() const { return dataDir(); }
std::string Store::accountsPath() const { return joinPath(dir(), "accounts.json"); }
std::string Store::contactsPath() const { return joinPath(dir(), "contacts.json"); }
std::string Store::settingsPath() const { return joinPath(dir(), "settings.json"); }
std::string Store::historyPath() const { return joinPath(dir(), "history.json"); }
std::string Store::discoveryCachePath() const { return joinPath(dir(), "discovery-cache.json"); }
std::string Store::peerCachePath() const { return joinPath(dir(), "peers.json"); }
std::string Store::smartModelPath() const { return joinPath(dir(), "model.json"); }

}  // namespace vc
