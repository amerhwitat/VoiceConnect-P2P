#include "store.h"

#include <algorithm>
#include <cstdio>
#include <cctype>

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

    Json peerRoot = readJson(peerCachePath());
    peer_cache.clear();
    if (peerRoot.has("peers")) {
        for (const auto& e : peerRoot["peers"].elements()) {
            Peer p;
            p.guid = e.getString("guid");
            p.nickname = e.getString("nickname");
            p.ip = e.getString("ip");
            p.voice_port = static_cast<uint16_t>(e.getInt("voice_port"));
            p.presence_port = static_cast<uint16_t>(e.getInt("presence_port"));
            p.lobby_id = static_cast<uint32_t>(e.getInt("lobby_id"));
            p.last_seen_ms = static_cast<uint64_t>(e.getInt("last_seen"));
            p.online = false;
            if (!p.guid.empty() && !p.ip.empty() && peer_cache.size() < 512) peer_cache.push_back(p);
        }
    }
    Json discovery = readJson(discoveryCachePath());
    discovery_cache_ = DiscoveryCache::fromJson(discovery, error);
    if (error && !error->empty()) {
        // An invalid or old cache is discarded; contacts and account data remain intact.
        discovery_cache_ = DiscoveryCache{};
        error->clear();
    }
    discovery_cache_.pruneExpired(nowSec() * 1000);

    std::string rnnState;
    if (readFile(smartRnnPath(), rnnState) && !rnnState.empty()) smart_rnn.deserialize(rnnState);

    Json modelRoot = readJson(smartModelPath());
    smart_profile.chat_sent = static_cast<uint64_t>(modelRoot.getInt("chat_sent"));
    smart_profile.calls_started = static_cast<uint64_t>(modelRoot.getInt("calls_started"));
    smart_profile.rooms_hosted = static_cast<uint64_t>(modelRoot.getInt("rooms_hosted"));
    smart_profile.updated = modelRoot.getInt("updated");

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

bool Store::savePeerCache() {
    Json root = Json::object();
    root.set("version", 1);
    root.set("updated", nowSec());
    Json peers = Json::array();
    const size_t start = peer_cache.size() > 512 ? peer_cache.size() - 512 : 0;
    for (size_t i = start; i < peer_cache.size(); ++i) {
        const Peer& p = peer_cache[i];
        if (p.guid.empty() || p.ip.empty()) continue;
        Json item = Json::object();
        item.set("guid", p.guid);
        item.set("nickname", p.nickname);
        item.set("ip", p.ip);
        item.set("voice_port", p.voice_port);
        item.set("presence_port", p.presence_port);
        item.set("lobby_id", p.lobby_id);
        item.set("last_seen", static_cast<int64_t>(p.last_seen_ms));
        peers.push(item);
    }
    root.set("peers", peers);
    return writeJson(peerCachePath(), root);
}

bool Store::exportBackup(const std::string& path, std::string* error) const {
    if (path.empty()) {
        if (error) *error = "backup path is empty";
        return false;
    }
    Json root = Json::object();
    root.set("format", "voiceconnect-p2p-backup");
    root.set("version", 1);
    root.set("exported_at", nowSec());

    Json accts = Json::array();
    for (const auto& account : accounts) accts.push(account.toJson());
    root.set("accounts", accts);
    root.set("active", active_guid);

    Json settingsCopy = settings.toJson();
    // A portable backup never silently exports proxy credentials. A user can
    // re-enter them on the target device after restore.
    settingsCopy.set("proxy_user", "");
    settingsCopy.set("proxy_pass", "");
    root.set("settings", settingsCopy);

    Json ct = Json::array();
    for (const auto& contact : contacts) ct.push(contact.toJson());
    root.set("contacts", ct);

    Json threads = Json::object();
    for (const auto& thread : history) {
        Json messages = Json::array();
        for (const auto& message : thread.second) messages.push(message.toJson());
        threads.set(thread.first, messages);
    }
    root.set("threads", threads);

    if (!writeFileAtomic(path, root.dump(2) + "\n")) {
        if (error) *error = "could not write backup file";
        return false;
    }
    if (error) error->clear();
    return true;
}

bool Store::restoreBackup(const std::string& path, bool restoreSecrets, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::string raw;
    if (!readFile(path, raw) || raw.empty()) return fail("backup file is missing or empty");
    std::string parseError;
    Json root = Json::parse(raw, &parseError);
    if (!parseError.empty() || !root.isObject()) return fail("backup JSON is invalid: " + parseError);
    if (root.getString("format") != "voiceconnect-p2p-backup" || root.getInt("version") != 1)
        return fail("unsupported backup format or version");
    if (!root["accounts"].isArray() || !root["contacts"].isArray() ||
        !root["settings"].isObject() || !root["threads"].isObject())
        return fail("backup is missing required account, contact, settings, or history data");

    std::vector<Account> restoredAccounts;
    std::set<std::string> accountIds;
    for (const auto& item : root["accounts"].elements()) {
        Account account = Account::fromJson(item);
        if (account.guid.empty() || !accountIds.insert(account.guid).second)
            return fail("backup contains an empty or duplicate account identifier");
        restoredAccounts.push_back(std::move(account));
    }
    const std::string restoredActive = root.getString("active");
    if (restoredAccounts.empty() || accountIds.count(restoredActive) == 0)
        return fail("backup active account does not match its account list");

    std::vector<Contact> restoredContacts;
    std::set<std::string> contactIds;
    for (const auto& item : root["contacts"].elements()) {
        Contact contact = Contact::fromJson(item);
        if (contact.guid.empty() || !contactIds.insert(contact.guid).second)
            return fail("backup contains an empty or duplicate contact identifier");
        restoredContacts.push_back(std::move(contact));
    }

    std::map<std::string, std::vector<ChatMessage>> restoredHistory;
    for (const auto& thread : root["threads"].items()) {
        if (!thread.second.isArray()) return fail("backup contains a malformed history thread");
        std::vector<ChatMessage> messages;
        for (const auto& item : thread.second.elements()) messages.push_back(ChatMessage::fromJson(item));
        restoredHistory.emplace(thread.first, std::move(messages));
    }

    Settings restoredSettings = Settings::fromJson(root["settings"]);
    if (!restoreSecrets) {
        restoredSettings.proxy_user = settings.proxy_user;
        restoredSettings.proxy_pass = settings.proxy_pass;
    }

    struct PreviousFile { std::string path; Json value; };
    std::vector<PreviousFile> previous{
        {accountsPath(), readJson(accountsPath())},
        {settingsPath(), readJson(settingsPath())},
        {contactsPath(), readJson(contactsPath())},
        {historyPath(), readJson(historyPath())}
    };

    Json accountRoot = Json::object();
    Json accountArray = Json::array();
    for (const auto& account : restoredAccounts) accountArray.push(account.toJson());
    accountRoot.set("accounts", accountArray);
    accountRoot.set("active", restoredActive);

    Json contactRoot = Json::object();
    Json contactArray = Json::array();
    for (const auto& contact : restoredContacts) contactArray.push(contact.toJson());
    contactRoot.set("version", 1);
    contactRoot.set("contacts", contactArray);

    Json historyRoot = Json::object();
    Json threadRoot = Json::object();
    for (const auto& thread : restoredHistory) {
        Json messages = Json::array();
        for (const auto& message : thread.second) messages.push(message.toJson());
        threadRoot.set(thread.first, messages);
    }
    historyRoot.set("threads", threadRoot);

    const Json replacements[] = {accountRoot, restoredSettings.toJson(), contactRoot, historyRoot};
    size_t written = 0;
    for (; written < previous.size(); ++written) {
        if (!writeJson(previous[written].path, replacements[written])) {
            while (written > 0) {
                --written;
                writeJson(previous[written].path, previous[written].value);
            }
            return fail("restore failed while writing application data; previous files were rolled back");
        }
    }

    accounts = std::move(restoredAccounts);
    active_guid = restoredActive;
    contacts = std::move(restoredContacts);
    history = std::move(restoredHistory);
    settings = std::move(restoredSettings);
    if (error) error->clear();
    return true;
}

bool Store::saveSmartModel() {
    Json root = Json::object();
    root.set("version", 1);
    root.set("updated", nowSec());
    root.set("chat_sent", static_cast<int64_t>(smart_profile.chat_sent));
    root.set("calls_started", static_cast<int64_t>(smart_profile.calls_started));
    root.set("rooms_hosted", static_cast<int64_t>(smart_profile.rooms_hosted));
    const bool countersSaved = writeJson(smartModelPath(), root);
    const bool rnnSaved = writeFileAtomic(smartRnnPath(), smart_rnn.serialize());
    return countersSaved && rnnSaved;
}

bool Store::observeSmartEvent(const std::string& event) {
    if (!settings.smart_learning_enabled) return false;
    if (event == "chat_sent") { ++smart_profile.chat_sent; smart_rnn.observe(0); }
    else if (event == "call_started") { ++smart_profile.calls_started; smart_rnn.observe(1); }
    else if (event == "room_hosted") { ++smart_profile.rooms_hosted; smart_rnn.observe(2); }
    else return false;
    smart_profile.updated = nowSec();
    return saveSmartModel();
}

bool Store::resetSmartModel() {
    smart_profile = SmartProfile{};
    const bool jsonRemoved = std::remove(smartModelPath().c_str()) == 0 || !fileExists(smartModelPath());
    const bool rnnRemoved = std::remove(smartRnnPath().c_str()) == 0 || !fileExists(smartRnnPath());
    smart_rnn = SmartRnn{};
    return jsonRemoved && rnnRemoved;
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
std::string Store::peerCachePath() const { return joinPath(dir(), "peers.json"); }
std::string Store::smartModelPath() const { return joinPath(dir(), "model.json"); }
<<<<<<< HEAD
std::string Store::smartRnnPath() const { return joinPath(dir(), "model.rnn"); }
=======
>>>>>>> origin/main
std::string Store::discoveryCachePath() const { return joinPath(dir(), "discovery-cache.json"); }

}  // namespace vc
