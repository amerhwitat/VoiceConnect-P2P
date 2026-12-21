#include "engine.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <random>

#include "json.h"
#include "protocol.h"
#include "util.h"

namespace vc {
namespace {

std::string encodeBase64(const std::string& raw) {
    return base64Encode(std::vector<uint8_t>(raw.begin(), raw.end()));
}

std::string decodeBase64(const std::string& b64) {
    auto bytes = base64Decode(b64);
    return std::string(bytes.begin(), bytes.end());
}

bool parseHostPort(const std::string& text, std::string& host, uint16_t& port, uint16_t defPort) {
    std::string s = trim(text);
    if (s.empty()) return false;
    if (startsWith(s, "udp://")) s = s.substr(6);
    auto colon = s.find_last_of(':');
    // IPv6 not supported by the v1 transport; require host:port or bare host.
    if (colon != std::string::npos && s.find(':') == colon) {
        host = trim(s.substr(0, colon));
        try {
            int p = std::stoi(s.substr(colon + 1));
            port = (p > 0 && p <= 65535) ? static_cast<uint16_t>(p) : defPort;
        } catch (...) {
            port = defPort;
        }
    } else {
        host = s;
        port = defPort;
    }
    return !host.empty();
}

}  // namespace

Engine::Engine() = default;

Engine::~Engine() { shutdown(); }

bool Engine::init(std::string* error) {
    netInit();
    std::string err;
    if (!store_.load(&err)) {
        if (error) *error = err;
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(settings_mutex_);
        settings_ = store_.settings;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& peer : store_.peer_cache) {
            Peer cached = peer;
            cached.online = false;
            cached.last_seen_ms = 0;
            peers_[cached.guid] = cached;
        }
    }
    seq_.store(static_cast<uint32_t>(nowMs() & 0x7FFFFFFF));
    addLog("info", "VoiceConnect P2P engine ready · build " __DATE__);
    addLog("info", "Loaded " + std::to_string(store_.peer_cache.size()) + " remembered peer endpoint(s) from peers.json");
    return true;
}

void Engine::shutdown() {
    stopServices();
    netShutdown();
}

Settings Engine::settings() const {
    std::lock_guard<std::mutex> lock(settings_mutex_);
    return settings_;
}

void Engine::applySettings(const Settings& s) {
    const bool needsRestart = servicesRunning();
    {
        std::lock_guard<std::mutex> lock(settings_mutex_);
        settings_ = s;
        settings_.presence_port = s.discovery_port;
        store_.settings = settings_;
    }
    store_.saveSettings();
    if (needsRestart) restartServices();
    addLog("info", "Settings applied · voice " + std::to_string(s.voice_port) + " · discovery " +
                       std::to_string(s.discovery_port) + " · lobby " + std::to_string(s.lobby_port));
}

void Engine::startServices() {
    if (running_.load()) return;
    Settings cfg = settings();
    std::string err;

    if (!disco_sock_.open(cfg.discovery_port, &err)) {
        last_error_ = err;
        addLog("error", err);
        return;
    }
    disco_sock_.setBroadcast(true);
    if (cfg.use_multicast) disco_sock_.joinMulticast("239.255.42.99");

    if (!lobby_sock_.open(cfg.lobby_port, &err)) {
        addLog("warn", std::string("lobby port unavailable (") + err + "), sharing discovery port");
        lobby_sock_.close();
    }
    lobby_sock_.setBroadcast(true);

    if (!voice_sock_.open(cfg.voice_port, &err)) {
        last_error_ = err;
        addLog("error", err);
        disco_sock_.close();
        lobby_sock_.close();
        return;
    }

    std::string audioErr;
    if (!audio_.start(cfg.capture_device, cfg.playback_device, &audioErr)) {
        addLog("warn", "audio: " + audioErr + " (running without a microphone)");
    } else {
        addLog("info", "audio in: " + audio_.activeCaptureName() + " · out: " + audio_.activePlaybackName());
    }

    audio_.setSpeakerGain(cfg.speaker_gain);
    running_.store(true);
    started_ms_.store(nowMs());
    net_thread_ = std::thread(&Engine::netLoop, this);
    audio_thread_ = std::thread(&Engine::audioLoop, this);
    resolver_thread_ = std::thread(&Engine::resolverLoop, this);

    local_ip_ = primaryLocalIp();
    if (local_ip_.empty()) local_ip_ = "127.0.0.1";

    IceConfig iceCfg;
    iceCfg.stun_servers = cfg.stun_servers;
    if (!cfg.turn_server.empty()) iceCfg.turn_server = cfg.turn_server;
    iceCfg.transport_port = cfg.voice_port;
    iceCfg.prefer_ipv4 = cfg.ip_family != "ipv6";
    iceCfg.allow_ipv6_fallback = cfg.ip_family != "ipv4";
    ice_.setConfig(iceCfg);
    ice_.start();
    addLog("net", "Listening · voice UDP " + std::to_string(voice_sock_.boundPort()) + " · discovery UDP " +
                      std::to_string(disco_sock_.boundPort()) + " · local " + local_ip_ +
                      (disco_sock_.dualStack() ? " · IPv4/IPv6" : " · IPv4 only"));
    addLog("info", "ICE gathering started (IPv4 first, " + std::to_string(iceCfg.stun_servers.size()) + " STUN servers)");
    tickDiscovery(nowMs());
    // Probe last-known peer endpoints immediately after startup. Discovery
    // replies still pass through the normal identity and packet validation.
    if (Account* me = store_.activeAccount()) {
        const auto probe = buildDiscover(*me, cfg, my_lobby_id_.load(), myLobbyName(), 1, 16,
                                         seq_.fetch_add(1), PKT_DISCOVER);
        size_t attempted = 0;
        for (const auto& cached : store_.peer_cache) {
            if (cached.ip.empty()) continue;
            const uint16_t port = cached.presence_port ? cached.presence_port : cfg.discovery_port;
            if (disco_sock_.sendTo(cached.ip, port, probe.data(), probe.size())) ++attempted;
        }
        addLog("net", "Reconnect discovery probes sent to " + std::to_string(attempted) +
                          " remembered peer endpoint(s)");
    }
}

void Engine::stopServices() {
    const bool wasRunning = running_.exchange(false);
    if (net_thread_.joinable()) net_thread_.join();
    if (audio_thread_.joinable()) audio_thread_.join();
    if (resolver_thread_.joinable()) resolver_thread_.join();
    if (wasRunning) {
        audio_.clearRemotes();
        addLog("net", "Services stopped");
    }
    ice_.stop();
    audio_.stop();
    disco_sock_.close();
    lobby_sock_.close();
    voice_sock_.close();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& kv : peers_) kv.second.online = false;
    }
}

void Engine::netLoop() {
    uint8_t buffer[65536];
    uint64_t lastBroadcast = 0, lastPing = 0, lastAnnounce = 0, lastSweep = 0, lastPrune = 0,
             lastCallPoll = 0;
    const uint64_t start = nowMs();
    while (running_.load()) {
        for (int i = 0; i < 8; ++i) {
            std::string ip;
            uint16_t port = 0;
            int n = disco_sock_.recvFrom(ip, port, buffer, sizeof(buffer), 1);
            if (n > 0) handlePacket(ip, port, buffer, static_cast<size_t>(n), false);
            else break;
        }
        for (int i = 0; i < 4; ++i) {
            std::string ip;
            uint16_t port = 0;
            int n = lobby_sock_.recvFrom(ip, port, buffer, sizeof(buffer), 0);
            if (n > 0) handlePacket(ip, port, buffer, static_cast<size_t>(n), false);
            else break;
        }
        for (int i = 0; i < 16; ++i) {
            std::string ip;
            uint16_t port = 0;
            int n = voice_sock_.recvFrom(ip, port, buffer, sizeof(buffer), 0);
            if (n > 0) handlePacket(ip, port, buffer, static_cast<size_t>(n), true);
            else break;
        }

        const uint64_t now = nowMs();
        tickDiscovery(now);
        if (now - lastBroadcast > 3000) {
            lastBroadcast = now;
            broadcastDiscover(PKT_DISCOVER);
        }
        if (now - lastPing > 5000) {
            lastPing = now;
            Settings cfg = settings();
            const auto pkt = buildPing(*store_.activeAccount(), seq_.fetch_add(1), PKT_PING);
            std::vector<std::string> targets;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (auto& kv : peers_)
                    if (kv.second.online && now - kv.second.last_seen_ms < 12000) targets.push_back(kv.first);
            }
            for (const auto& g : targets) sendToPeer(g, pkt);
            (void)cfg;
        }
        if (hosting_.load() && now - lastAnnounce > 4000) {
            lastAnnounce = now;
            Settings cfg = settings();
            Account* me = store_.activeAccount();
            if (me) {
                Lobby l;
                l.id = my_lobby_id_.load();
                l.name = myLobbyName();
                l.max_members = 16;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    auto it = lobbies_.find(l.id);
                    if (it != lobbies_.end()) l = it->second;
                    l.members = 1;
                    for (const auto& kv : peers_)
                        if (kv.second.lobby_id == l.id && kv.second.online) ++l.members;
                }
                const auto pkt = buildLobbyAnnounce(*me, l, seq_.fetch_add(1));
                std::vector<std::string> bcasts;
                for (const auto& ni : localInterfaces()) bcasts.push_back(ni.broadcast);
                bcasts.push_back("255.255.255.255");
                bcasts.push_back("239.255.42.99");
                for (const auto& b : bcasts) {
                    lobby_sock_.sendTo(b, cfg.lobby_port, pkt.data(), pkt.size());
                    disco_sock_.sendTo(b, cfg.discovery_port, pkt.data(), pkt.size());
                    tx_packets_.fetch_add(2);
                }
                // Unicast to peers we already discovered: their ports may differ.
                std::vector<std::pair<std::string, uint16_t>> peerEndpoints;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    for (const auto& kv : peers_)
                        if (kv.second.online && kv.second.presence_port)
                            peerEndpoints.emplace_back(kv.second.ip, kv.second.presence_port);
                }
                for (const auto& ep : peerEndpoints)
                    disco_sock_.sendTo(ep.first, ep.second, pkt.data(), pkt.size());
            }
        }
        if (now - lastSweep > 30000) {
            lastSweep = now;
            Settings cfg = settings();
            if (cfg.use_subnet_sweep) sendSweep();
        }
        if (now - lastPrune > 5000) {
            lastPrune = now;
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto it = peers_.begin(); it != peers_.end();) {
                const bool quiet = now - it->second.last_seen_ms > 25000;
                if (quiet && !call_peers_.count(it->first)) {
                    it = peers_.erase(it);
                } else {
                    it->second.online = !quiet || call_peers_.count(it->first) > 0;
                    ++it;
                }
            }
            for (auto it = lobbies_.begin(); it != lobbies_.end();) {
                const bool mine = it->first == my_lobby_id_.load();
                if (!mine && now - it->second.last_seen_ms > 35000) it = lobbies_.erase(it);
                else ++it;
            }
        }
        if (now - lastCallPoll > 500) {
            lastCallPoll = now;
            pollCallSessions(now);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    (void)start;
}

void Engine::audioLoop() {
    using clock = std::chrono::steady_clock;
    auto next = clock::now();
    std::vector<int16_t> pending;
    pending.reserve(4096);
    while (running_.load()) {
        next += std::chrono::milliseconds(5);
        std::this_thread::sleep_until(next);

        const Settings cfg = settings();
        audio_.setSpeakerGain(deafened_.load() ? 0.0f : cfg.speaker_gain);

        int16_t chunk[1024];
        const size_t got = audio_.readCapture(chunk, sizeof(chunk) / sizeof(chunk[0]));
        if (got) pending.insert(pending.end(), chunk, chunk + got);

        const bool pttBlocked = cfg.push_to_talk && !ptt_active_.load();
        // Never emit legacy plaintext voice frames unless the user explicitly
        // enabled the compatibility downgrade in settings.
        const bool canSend = cfg.allow_legacy_plaintext && !muted_.load() && !pttBlocked && !deafened_.load();
        while (pending.size() >= 320) {
            if (canSend) {
                const auto targets = callTargets();
                if (!targets.empty()) {
                    float gain = cfg.mic_gain;
                    const int16_t* src = pending.data();
                    int16_t scaled[320];
                    for (int i = 0; i < 320; ++i) {
                        float v = static_cast<float>(src[i]) * gain;
                        if (std::abs(v) < cfg.noise_gate * 32768.0f) v = 0.0f;
                        scaled[i] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, v)));
                    }
                    Account* me = store_.activeAccount();
                    if (me) {
                        const auto pkt = buildVoice(*me, scaled, 320, seq_.fetch_add(1));
                        for (const auto& g : targets) sendToPeer(g, pkt, true);
                        voice_frames_sent_.fetch_add(1);
                    }
                }
            }
            pending.erase(pending.begin(), pending.begin() + 320);
            if (pending.size() > 6400) pending.clear();
        }
    }
}

void Engine::resolverLoop() {
    uint64_t last = 0;
    while (running_.load()) {
        const uint64_t now = nowMs();
        // Resolve configured peers immediately on service startup. A zero
        // timestamp must not be treated as a recent successful resolution.
        if (last == 0 || now - last > 60000) {
            last = now;
            Settings cfg = settings();
            std::vector<ResolvedPeer> out;
            std::vector<std::string> sources;
            if (cfg.use_bootstrap)
                for (const auto& b : cfg.bootstrap_servers) sources.push_back(b);
            for (const auto& k : cfg.known_peers) sources.push_back(k);
            for (const auto& s : sources) {
                std::string host;
                uint16_t port = cfg.discovery_port;
                if (!parseHostPort(s, host, port, cfg.discovery_port)) continue;
                ResolvedPeer rp;
                rp.host = host;
                rp.port = port;
                rp.resolved_ms = now;
                rp.ips = resolveHost(host, port);
                {
                    std::lock_guard<std::mutex> lock(resolve_mutex_);
                    for (const auto& ip : rp.ips) {
                        const auto key = std::make_pair(ip, port);
                        if (std::find(resolved_targets_.begin(), resolved_targets_.end(), key) == resolved_targets_.end())
                            resolved_targets_.push_back(key);
                    }
                }
                out.push_back(std::move(rp));
            }
            std::lock_guard<std::mutex> lock(resolve_mutex_);
            resolved_ = std::move(out);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
}

void Engine::handlePacket(const std::string& ip, uint16_t port, const uint8_t* data, size_t size, bool voiceSocket) {
    Packet p;
    if (!parsePacket(data, size, p)) return;
    rx_packets_.fetch_add(1);
    rx_bytes_.fetch_add(size);
    switch (p.type) {
        case PKT_VOICE:
            if (voiceSocket) handleVoice(ip, p);
            break;
        case PKT_DISCOVER:
            handleDiscover(ip, port, p);
            break;
        case PKT_DISCOVER_REPLY:
            handleDiscover(ip, port, p);
            break;
        case PKT_PING: {
            PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
            uint32_t sent = r.u32();
            Account* me = store_.activeAccount();
            if (me) {
                PacketWriter w(PKT_PONG, guidLow64(me->guid), seq_.fetch_add(1));
                w.u32(sent);
                disco_sock_.sendTo(ip, port, w.data().data(), w.data().size());
            }
            break;
        }
        case PKT_PONG: {
            PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
            const uint32_t sent = r.u32();
            const uint32_t now = static_cast<uint32_t>(nowMs());
            const int rtt = static_cast<int>((now - sent) & 0x7FFFFFFF);
            rtt_ms_.store(rtt);
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto& kv : peers_) {
                if (kv.second.ip == ip) {
                    kv.second.rtt_ms = rtt;
                    kv.second.last_seen_ms = nowMs();
                    kv.second.online = true;
                }
            }
            break;
        }
        case PKT_LOBBY_ANNOUNCE:
            handleLobbyAnnounce(ip, port, p);
            break;
        case PKT_LOBBY_QUERY: {
            if (hosting_.load()) {
                Settings cfg = settings();
                Account* me = store_.activeAccount();
                Lobby l;
                l.id = my_lobby_id_.load();
                l.name = myLobbyName();
                l.port = cfg.voice_port;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    auto it = lobbies_.find(l.id);
                    if (it != lobbies_.end()) l = it->second;
                }
                if (me) {
                    const auto pkt = buildLobbyAnnounce(*me, l, seq_.fetch_add(1));
                    lobby_sock_.sendTo(ip, port, pkt.data(), pkt.size());
                }
            }
            break;
        }
        case PKT_CONTACT_REQ: {
            std::string guid;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (const auto& kv : peers_)
                    if (guidLow64(kv.first) == p.src_guid_low) guid = kv.first;
            }
            if (!guid.empty()) {
                Account* me = store_.activeAccount();
                if (me) sendToPeer(guid, buildContactCard(*me, settings(), seq_.fetch_add(1)));
            }
            break;
        }
        case PKT_CONTACT_CARD:
            handleContactCard(ip, port, p);
            break;
        case PKT_TEXT:
            handleText(ip, port, p);
            break;
        case PKT_AVATAR_REQ: {
            std::string guid;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (auto& kv : peers_)
                    if (guidLow64(kv.first) == p.src_guid_low) guid = kv.first;
            }
            if (!guid.empty()) sendAvatar(guid);
            break;
        }
        case PKT_AVATAR_CHUNK:
            handleAvatarChunk(ip, p);
            break;
        case PKT_BYE: {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto it = peers_.begin(); it != peers_.end(); ++it) {
                if (guidLow64(it->first) == p.src_guid_low) {
                    peers_.erase(it);
                    break;
                }
            }
            break;
        }
        default:
            break;
    }
}

void Engine::handleDiscover(const std::string& ip, uint16_t port, const Packet& p) {
    PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
    DiscoverInfo info;
    info.guid = r.str8();
    const std::string nick = r.str8();
    info.has_avatar = r.u8() != 0;
    info.voice_port = r.u16();
    info.presence_port = r.u16();
    info.status = r.u8();
    info.lobby_id = r.u32();
    info.lobby_name = r.str8();
    info.lobby_members = r.u16();
    info.lobby_max = r.u16();
    info.lobby_open = r.u8() != 0;
    if (!r.ok() || info.guid.empty()) return;

    Account* me = store_.activeAccount();
    if (!me || info.guid == me->guid) return;

    Peer peer;
    peer.guid = info.guid;
    peer.nickname = nick;
    peer.ip = ip;
    peer.voice_port = info.voice_port;
    peer.presence_port = info.presence_port ? info.presence_port : port;
    peer.lobby_id = info.lobby_id;
    peer.online = true;
    peer.last_seen_ms = nowMs();
    peer.is_server = info.lobby_id == 0 && info.status == 2;
    peer.contact = store_.findContact(info.guid) != nullptr;

    if (p.type == PKT_DISCOVER) {
        const Settings cfg = settings();
        const auto reply = buildDiscover(*me, cfg, my_lobby_id_.load(), myLobbyName(), 1, 16, seq_.fetch_add(1), PKT_DISCOVER_REPLY);
        disco_sock_.sendTo(ip, port, reply.data(), reply.size());
        tx_packets_.fetch_add(1);
    }

    mergePeer(peer);
    if (info.lobby_id != 0 && !info.lobby_name.empty()) {
        bool isNew = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = lobbies_.find(info.lobby_id);
            if (it == lobbies_.end()) {
                Lobby l;
                l.id = info.lobby_id;
                l.name = info.lobby_name;
                l.host_guid = info.guid;
                l.host_nickname = nick;
                l.ip = ip;
                l.port = info.voice_port;
                l.members = std::max(1, info.lobby_members);
                l.max_members = info.lobby_max ? info.lobby_max : 16;
                l.open = info.lobby_open;
                l.last_seen_ms = nowMs();
                lobbies_[l.id] = l;
                isNew = true;
            } else {
                Lobby& l = it->second;
                l.name = info.lobby_name;
                l.ip = ip;
                l.port = info.voice_port;
                l.members = std::max(l.members, info.lobby_members);
                l.max_members = info.lobby_max ? info.lobby_max : l.max_members;
                l.open = info.lobby_open;
                l.host_guid = info.guid;
                l.host_nickname = nick;
                l.last_seen_ms = nowMs();
            }
        }
        if (isNew) addLog("net", "Lobby found via discovery: " + info.lobby_name);
    }
    if (info.has_avatar) requestAvatarIfNeeded(info.guid, peer);
    if (peer.contact) {
        if (Contact* c = store_.findContact(info.guid)) {
            c->last_seen = nowSec();
            c->ip = ip;
            c->voice_port = info.voice_port;
            c->presence_port = peer.presence_port;
        }
    }
}

void Engine::handleLobbyAnnounce(const std::string& ip, uint16_t port, const Packet& p) {
    PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
    Lobby l;
    l.id = r.u32();
    l.name = r.str8();
    l.members = r.u16();
    l.max_members = r.u16();
    l.open = r.u8() != 0;
    l.host_guid = r.str8();
    l.host_nickname = r.str8();
    l.port = r.u16();
    l.ip = ip;
    l.last_seen_ms = nowMs();
    if (!r.ok() || l.id == 0) return;
    Account* me = store_.activeAccount();
    if (me && l.host_guid == me->guid) return;
    if (l.port == 0) l.port = settings().voice_port;
    l.joined = (l.id == my_lobby_id_.load());
    bool isNew = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = lobbies_.find(l.id);
        if (it == lobbies_.end()) {
            lobbies_[l.id] = l;
            isNew = true;
        } else {
            Lobby& existing = it->second;
            existing.name = l.name;
            existing.members = l.members;
            existing.max_members = l.max_members;
            existing.open = l.open;
            existing.host_guid = l.host_guid;
            existing.host_nickname = l.host_nickname;
            existing.ip = l.ip;
            existing.port = l.port;
            existing.last_seen_ms = l.last_seen_ms;
            existing.joined = l.joined;
        }
    }
    if (isNew) addLog("net", "Lobby found: " + l.name + " (" + std::to_string(l.members) + "/" +
                                 std::to_string(l.max_members) + ")");
    (void)port;
}

void Engine::handleText(const std::string& ip, uint16_t port, const Packet& p) {
    if (!settings().allow_legacy_plaintext) return;
    PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
    const std::string text = r.str16();
    const std::string guid = r.str8();
    const std::string nick = r.str8();
    if (!r.ok() || text.empty() || guid.empty()) return;
    Account* me = store_.activeAccount();
    if (!me || guid == me->guid) return;

    Peer peer;
    peer.guid = guid;
    peer.nickname = nick;
    peer.ip = ip;
    peer.presence_port = port;
    peer.online = true;
    peer.last_seen_ms = nowMs();
    peer.contact = store_.findContact(guid) != nullptr;
    mergePeer(peer);

    ChatMessage m;
    m.from_guid = guid;
    m.from_nick = nick;
    m.to = "global";
    m.text = text;
    m.ts = nowSec();
    m.outgoing = false;
    store_.appendMessage(m);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        unread_["global"]++;
    }
    addLog("chat", nick + ": " + ellipsize(text, 60));
}

void Engine::handleContactCard(const std::string& ip, uint16_t port, const Packet& p) {
    PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
    const std::string json = r.str16();
    if (!r.ok()) return;
    std::string err;
    Json card = Json::parse(json, &err);
    if (!err.empty()) return;
    const std::string guid = card.getString("guid");
    Account* me = store_.activeAccount();
    if (guid.empty() || (me && guid == me->guid)) return;

    Contact c;
    c.guid = guid;
    c.nickname = card.getString("nickname");
    c.ip = ip;
    c.voice_port = static_cast<uint16_t>(card.getInt("voice_port"));
    c.presence_port = static_cast<uint16_t>(card.getInt("presence_port", port));
    c.last_seen = nowSec();
    c.added = nowSec();
    store_.upsertContact(c);
    addLog("contact", "Contact card received: " + c.nickname);

    Peer peer;
    peer.guid = guid;
    peer.nickname = c.nickname;
    peer.ip = ip;
    peer.voice_port = c.voice_port;
    peer.presence_port = c.presence_port;
    peer.online = true;
    peer.last_seen_ms = nowMs();
    peer.contact = true;
    mergePeer(peer);
    if (card.getBool("has_avatar")) requestAvatarIfNeeded(guid, peer);
}

void Engine::handleAvatarChunk(const std::string& ip, const Packet& p) {
    PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
    const uint16_t total = r.u16();
    const uint16_t offset = r.u16();
    std::string chunk = r.bytes(r.remaining());
    if (!r.ok() || total == 0 || chunk.empty()) return;
    std::string guid;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& kv : peers_)
            if (guidLow64(kv.first) == p.src_guid_low) guid = kv.first;
    }
    if (guid.empty()) return;
    std::lock_guard<std::mutex> lock(avatar_mutex_);
    AvatarRx& rx = avatar_rx_[guid];
    if (rx.data.size() != total) {
        rx.data.assign(total, '\0');
        rx.got.assign((total + 1023) / 1024, false);
        rx.received = 0;
        rx.started_ms = nowMs();
    }
    const size_t end = std::min<size_t>(static_cast<size_t>(offset) + chunk.size(), total);
    std::memcpy(&rx.data[offset], chunk.data(), end - offset);
    const size_t slot = offset / 1024;
    if (slot < rx.got.size() && !rx.got[slot]) {
        rx.got[slot] = true;
        rx.received += end - offset;
    }
    bool complete = rx.received >= total;
    if (complete) {
        const std::string b64 = encodeBase64(rx.data);
        avatar_rx_.erase(guid);
        if (Peer* peer = [&]() -> Peer* {
                std::lock_guard<std::mutex> lk(mutex_);
                auto it = peers_.find(guid);
                return it == peers_.end() ? nullptr : &it->second;
            }()) {
            peer->avatar_b64 = b64;
        }
        if (Contact* c = store_.findContact(guid)) {
            c->avatar_b64 = b64;
            store_.saveContacts();
        }
        addLog("contact", "Avatar received (" + formatBytes(total) + ") from " + ellipsize(guid, 8));
    }
    (void)ip;
}

void Engine::handleVoice(const std::string& ip, const Packet& p) {
    if (!settings().allow_legacy_plaintext) return;
    PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
    const uint16_t rate = r.u16();
    const uint16_t channels = r.u16();
    const uint16_t samples = r.u16();
    if (!r.ok() || rate != kVoiceSampleRate || channels != 1 || samples == 0 || samples > 4096) return;
    std::string pcm = r.bytes(static_cast<size_t>(samples) * 2);
    if (!r.ok()) return;

    std::string guid;
    bool allowed = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& kv : peers_) {
            if (guidLow64(kv.first) != p.src_guid_low) continue;
            guid = kv.first;
            kv.second.last_seen_ms = nowMs();
            kv.second.online = true;
            kv.second.ip = ip;
            // First media from the peer advances the call lifecycle.
            auto cs = call_sessions_.find(guid);
            if (cs != call_sessions_.end()) cs->second.markConnected(nowMs());
            allowed = !deafened_.load() &&
                      (call_peers_.count(guid) || (my_lobby_id_.load() != 0 && kv.second.lobby_id == my_lobby_id_.load()) ||
                       store_.findContact(guid) != nullptr || call_active_.load());
            break;
        }
    }
    if (guid.empty() || !allowed) return;
    audio_.pushRemote(guid, reinterpret_cast<const int16_t*>(pcm.data()), samples);
    voice_frames_recv_.fetch_add(1);
}

void Engine::tickDiscovery(uint64_t now) {
    (void)now;
    Settings cfg = settings();
    Account* me = store_.activeAccount();
    if (!me) return;
    std::vector<std::pair<std::string, uint16_t>> targets;
    {
        std::lock_guard<std::mutex> lock(resolve_mutex_);
        targets = resolved_targets_;
    }
    if (targets.empty()) return;
    const auto pkt = buildDiscover(*me, cfg, my_lobby_id_.load(), myLobbyName(), 1, 16, seq_.fetch_add(1));
    for (const auto& t : targets) {
        disco_sock_.sendTo(t.first, t.second, pkt.data(), pkt.size());
        tx_packets_.fetch_add(1);
    }
}

void Engine::broadcastDiscover(uint8_t type) {
    Settings cfg = settings();
    Account* me = store_.activeAccount();
    if (!me) return;
    Lobby mine;
    mine.id = my_lobby_id_.load();
    mine.name = myLobbyName();
    int members = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& kv : peers_)
            if (mine.id != 0 && kv.second.lobby_id == mine.id) ++members;
    }
    const auto pkt = buildDiscover(*me, cfg, mine.id, mine.name, members + 1, 16, seq_.fetch_add(1), type);

    std::vector<std::string> targets;
    if (cfg.use_broadcast) {
        targets.push_back("255.255.255.255");
        for (const auto& ni : localInterfaces()) {
            if (ni.family == 4 && !ni.broadcast.empty()) targets.push_back(ni.broadcast);
        }
    }
    if (cfg.use_multicast) targets.push_back("239.255.42.99");

    {
        std::lock_guard<std::mutex> lock(resolve_mutex_);
        for (const auto& t : resolved_targets_) targets.push_back(t.first);
    }
    for (const auto& t : targets) {
        disco_sock_.sendTo(t, cfg.discovery_port, pkt.data(), pkt.size());
        tx_packets_.fetch_add(1);
        tx_bytes_.fetch_add(pkt.size());
    }
}

void Engine::sendSweep() {
    Settings cfg = settings();
    Account* me = store_.activeAccount();
    if (!me || !disco_sock_.valid()) return;
    const auto pkt = buildDiscover(*me, cfg, my_lobby_id_.load(), myLobbyName(), 1, 16, seq_.fetch_add(1));

    std::vector<std::pair<std::string, uint16_t>> targets;
    for (const auto& ni : localInterfaces()) {
        if (ni.family != 4) continue;  // IPv6 carries no broadcast sweep
        auto octets = split(ni.ip, '.');
        auto maskOctets = split(ni.mask, '.');
        if (octets.size() != 4 || maskOctets.size() != 4) continue;
        int ipv[4], mv[4];
        for (int i = 0; i < 4; ++i) {
            ipv[i] = std::atoi(octets[i].c_str());
            mv[i] = std::atoi(maskOctets[i].c_str());
        }
        for (int a = 1; a < 255; ++a) {
            std::string ip = std::to_string(ipv[0] & mv[0]) + "." + std::to_string(ipv[1] & mv[1]) + "." +
                             std::to_string(ipv[2] & mv[2]) + "." + std::to_string(a);
            if (ip == ni.ip) continue;
            targets.emplace_back(ip, cfg.discovery_port);
        }
    }
    // Known peers first so they are always probed.
    for (const auto& k : cfg.known_peers) {
        std::string host;
        uint16_t port = cfg.discovery_port;
        if (parseHostPort(k, host, port, cfg.discovery_port)) targets.emplace_back(host, port);
    }
    if (targets.empty()) return;

    int threads = cfg.sweep_threads > 0 ? cfg.sweep_threads : static_cast<int>(std::thread::hardware_concurrency());
    threads = std::max(1, std::min(threads, 32));
    sweep_total_.store(static_cast<int>(targets.size()));
    sweep_progress_.store(0);
    sweep_threads_.store(threads);

    std::atomic<size_t> cursor{0};
    std::vector<std::thread> workers;
    workers.reserve(static_cast<size_t>(threads));
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([&, this]() {
            while (running_.load()) {
                const size_t i = cursor.fetch_add(1);
                if (i >= targets.size()) break;
                disco_sock_.sendTo(targets[i].first, targets[i].second, pkt.data(), pkt.size());
                tx_packets_.fetch_add(1);
                tx_bytes_.fetch_add(pkt.size());
                sweep_progress_.fetch_add(1);
            }
        });
    }
    for (auto& w : workers) w.join();
    addLog("net", "Peer sweep complete · " + std::to_string(targets.size()) + " probes on " + std::to_string(threads) +
                      " threads");
}

void Engine::sendToPeer(const std::string& guid, const std::vector<uint8_t>& data, bool voice) {
    std::string ip;
    uint16_t port = 0;
    if (!resolveEndpoint(guid, ip, port)) return;
    Settings cfg = settings();
    if (voice) port = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = peers_.find(guid);
        if (it != peers_.end()) {
            if (voice) port = it->second.voice_port;
            else if (it->second.presence_port) port = it->second.presence_port;
        }
    }
    if (!port) port = voice ? cfg.voice_port : cfg.discovery_port;
    if (voice) {
        if (voice_sock_.sendTo(ip, port, data.data(), data.size())) {
            tx_packets_.fetch_add(1);
            tx_bytes_.fetch_add(data.size());
        }
    } else {
        if (disco_sock_.sendTo(ip, port, data.data(), data.size())) {
            tx_packets_.fetch_add(1);
            tx_bytes_.fetch_add(data.size());
        }
    }
}

bool Engine::resolveEndpoint(const std::string& guid, std::string& ip, uint16_t& port) const {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = peers_.find(guid);
        if (it != peers_.end() && !it->second.ip.empty()) {
            ip = it->second.ip;
            port = it->second.presence_port;
            return true;
        }
    }
    if (const Contact* c = const_cast<Store&>(store_).findContact(guid)) {
        if (!c->ip.empty()) {
            ip = c->ip;
            port = c->presence_port;
            return true;
        }
    }
    return false;
}

void Engine::sendAvatar(const std::string& guid) {
    Account* me = store_.activeAccount();
    if (!me || me->avatar_b64.empty()) return;
    const std::string png = decodeBase64(me->avatar_b64);
    if (png.empty()) return;
    for (size_t off = 0; off < png.size(); off += 1024) {
        const auto pkt = buildAvatarChunk(*me, png, off, seq_.fetch_add(1));
        sendToPeer(guid, pkt);
    }
}

void Engine::requestAvatarIfNeeded(const std::string& guid, const Peer& peer) {
    (void)peer;
    if (store_.activeAccount() && guid == store_.activeAccount()->guid) return;
    {
        std::lock_guard<std::mutex> lock(avatar_mutex_);
        auto it = avatar_requested_ms_.find(guid);
        if (it != avatar_requested_ms_.end() && nowMs() - it->second < 5 * 60 * 1000) return;
        avatar_requested_ms_[guid] = nowMs();
    }
    Account* me = store_.activeAccount();
    if (!me) return;
    const auto pkt = buildAvatarRequest(*me, seq_.fetch_add(1));
    sendToPeer(guid, pkt);
}

void Engine::mergePeer(const Peer& p) {
    Peer snapshot = p;
    snapshot.online = false;
    snapshot.last_seen_ms = nowMs();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = peers_.find(p.guid);
        if (it == peers_.end()) {
            if (peers_.size() >= 512) return;
            Peer fresh = p;
            if (fresh.nickname.empty()) fresh.nickname = "Peer";
            peers_[p.guid] = fresh;
        } else {
            Peer& e = it->second;
            e.ip = p.ip;
            if (!p.nickname.empty()) e.nickname = p.nickname;
            if (p.voice_port) e.voice_port = p.voice_port;
            if (p.presence_port) e.presence_port = p.presence_port;
            e.lobby_id = p.lobby_id;
            e.online = true;
            e.last_seen_ms = nowMs();
            e.contact = p.contact || store_.findContact(e.guid) != nullptr;
            if (!p.avatar_b64.empty()) e.avatar_b64 = p.avatar_b64;
            snapshot = e;
            snapshot.online = false;
        }
    }
    // Keep an offline reconnect hint. This is not authentication: a peer must
    // still prove its identity when it reconnects.
    auto cached = std::find_if(store_.peer_cache.begin(), store_.peer_cache.end(),
                               [&](const Peer& item) { return item.guid == snapshot.guid; });
    if (cached == store_.peer_cache.end()) {
        if (store_.peer_cache.size() >= 512) store_.peer_cache.erase(store_.peer_cache.begin());
        store_.peer_cache.push_back(snapshot);
    } else {
        *cached = snapshot;
    }
    store_.savePeerCache();
}

void Engine::sendText(const std::string& text, const std::string& targetGuid) {
    const std::string body = trim(text);
    if (body.empty()) return;
    if (!settings().allow_legacy_plaintext) {
        addLog("security", "Message not sent: no authenticated secure peer session is available; plaintext compatibility is disabled");
        return;
    }
    Account* me = store_.activeAccount();
    if (!me) return;
    store_.observeSmartEvent("chat_sent");
    const auto pkt = buildText(*me, body, seq_.fetch_add(1));
    const std::string thread = targetGuid.empty() ? "global" : "dm:" + targetGuid;
    if (targetGuid.empty()) {
        Settings cfg = settings();
        std::vector<std::string> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& kv : peers_) {
                if (!kv.second.online) continue;
                if (my_lobby_id_.load() != 0 && kv.second.lobby_id != my_lobby_id_.load()) continue;
                targets.push_back(kv.first);
            }
        }
        for (const auto& g : targets) sendToPeer(g, pkt);
        if (targets.empty()) {
            std::vector<std::string> bcasts{"255.255.255.255"};
            for (const auto& ni : localInterfaces()) bcasts.push_back(ni.broadcast);
            for (const auto& b : bcasts) disco_sock_.sendTo(b, cfg.discovery_port, pkt.data(), pkt.size());
        }
    } else {
        sendToPeer(targetGuid, pkt);
    }
    ChatMessage m;
    m.from_guid = me->guid;
    m.from_nick = me->uniqueName();
    m.to = thread;
    m.text = body;
    m.ts = nowSec();
    m.outgoing = true;
    store_.appendMessage(m);
    addLog("chat", "me: " + ellipsize(body, 60));
}

void Engine::requestContactCard(const std::string& guid) {
    Account* me = store_.activeAccount();
    if (!me) return;
    const auto pkt = buildPing(*me, seq_.fetch_add(1), PKT_CONTACT_REQ);
    sendToPeer(guid, pkt);
    addLog("contact", "Requested contact card from " + ellipsize(guid, 8));
}

void Engine::sendContactsTo(const std::string& guid) {
    Account* me = store_.activeAccount();
    if (!me) return;
    const Settings cfg = settings();
    if (!guid.empty()) {
        sendToPeer(guid, buildContactCard(*me, cfg, seq_.fetch_add(1)));
        return;
    }
    // Unknown requester: reply to every recently seen peer (cheap, idempotent).
    std::vector<std::string> targets;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& kv : peers_)
            if (kv.second.online) targets.push_back(kv.first);
    }
    for (const auto& g : targets) sendToPeer(g, buildContactCard(*me, cfg, seq_.fetch_add(1)));
}

void Engine::addKnownPeer(const std::string& hostport) {
    std::string host;
    uint16_t port = 0;
    Settings cfg = settings();
    if (!parseHostPort(hostport, host, port, cfg.discovery_port)) return;
    for (const auto& k : cfg.known_peers) {
        std::string h;
        uint16_t p = 0;
        if (parseHostPort(k, h, p, cfg.discovery_port) && h == host && p == port) return;
    }
    cfg.known_peers.push_back(hostport);
    applySettings(cfg);
    addLog("net", "Known peer added: " + hostport);
}

void Engine::removeKnownPeer(const std::string& hostport) {
    Settings cfg = settings();
    auto& v = cfg.known_peers;
    v.erase(std::remove(v.begin(), v.end(), hostport), v.end());
    applySettings(cfg);
}

bool Engine::hostLobby(const std::string& name, int maxMembers, bool open) {
    if (!running_.load()) {
        last_error_ = "services not running";
        return false;
    }
    std::random_device rd;
    uint32_t id = rd() & 0x7FFFFFFF;
    if (id == 0) id = 1;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        Lobby l;
        l.id = id;
        l.name = name.empty() ? "VoiceConnect Room" : name;
        l.max_members = std::max(2, maxMembers);
        l.open = open;
        l.members = 1;
        l.port = settings().voice_port;
        l.last_seen_ms = nowMs();
        l.joined = true;
        if (Account* me = store_.activeAccount()) {
            l.host_guid = me->guid;
            l.host_nickname = me->uniqueName();
        }
        lobbies_[id] = l;
    }
    my_lobby_id_.store(id);
    store_.observeSmartEvent("room_hosted");
    hosting_.store(true);
    call_active_.store(false);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        call_peers_.clear();
        for (auto& kv : call_sessions_)
            if (kv.second.isActive())
                kv.second.end(CallEndReason::Superseded, nowMs());
    }
    broadcastDiscover(PKT_DISCOVER);
    addLog("lobby", "Hosting lobby \"" + name + "\" · id " + std::to_string(id));
    return true;
}

bool Engine::joinLobby(uint32_t id) {
    Lobby l;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = lobbies_.find(id);
        if (it == lobbies_.end()) return false;
        l = it->second;
    }
    if (!l.open) {
        last_error_ = "lobby is locked";
        return false;
    }
    my_lobby_id_.store(id);
    hosting_.store(false);
    call_active_.store(false);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        call_peers_.clear();
        for (auto& kv : call_sessions_)
            if (kv.second.isActive())
                kv.second.end(CallEndReason::Superseded, nowMs());
        for (auto& kv : lobbies_) kv.second.joined = (kv.first == id);
    }
    Account* me = store_.activeAccount();
    if (me) {
        const Settings cfg = settings();
        const auto joinPkt = buildPing(*me, seq_.fetch_add(1), PKT_LOBBY_JOIN);
        disco_sock_.sendTo(l.ip, cfg.discovery_port, joinPkt.data(), joinPkt.size());
    }
    broadcastDiscover(PKT_DISCOVER);
    addLog("lobby", "Joined lobby \"" + l.name + "\" (" + l.ip + ")");
    return true;
}

bool Engine::joinLobbyByHost(const std::string& guid) {
    uint32_t id = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& kv : lobbies_)
            if (kv.second.host_guid == guid) {
                id = kv.first;
                break;
            }
    }
    if (id) return joinLobby(id);
    return callPeer(guid);
}

void Engine::leaveLobby() {
    const uint32_t id = my_lobby_id_.load();
    my_lobby_id_.store(0);
    hosting_.store(false);
    call_active_.store(false);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lobbies_.erase(id);
        call_peers_.clear();
        for (auto& kv : call_sessions_)
            if (kv.second.isActive())
                kv.second.end(CallEndReason::Superseded, nowMs());
        for (auto& kv : lobbies_) kv.second.joined = false;
    }
    addLog("lobby", "Left lobby");
}

bool Engine::callPeer(const std::string& guid) {
    std::string ip;
    uint16_t port = 0;
    if (!resolveEndpoint(guid, ip, port)) {
        last_error_ = "peer endpoint unknown";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        call_peers_.insert(guid);
        CallSession& session = call_sessions_[guid];
        if (!session.isActive()) session.invite(guid, nowMs());
    }
    call_active_.store(true);
    store_.observeSmartEvent("call_started");
    Account* me = store_.activeAccount();
    if (me) sendToPeer(guid, buildPing(*me, seq_.fetch_add(1), PKT_PING));
    addLog("call", "Calling " + ellipsize(guid, 8));
    return true;
}

bool Engine::callGroup() {
    std::vector<std::string> targets;
    const uint32_t room = my_lobby_id_.load();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : peers_) {
            const Peer& peer = entry.second;
            if (!peer.online) continue;
            if (room != 0 && peer.lobby_id != room) continue;
            targets.push_back(entry.first);
        }
    }
    size_t startedCount = 0;
    for (const auto& guid : targets) if (callPeer(guid)) ++startedCount;
    const bool started = startedCount != 0;
    if (!started) {
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_ = "no reachable peers available for group call";
    } else {
        addLog("call", "Group call started with " + std::to_string(startedCount) + " peer(s)");
    }
    return started;
}

void Engine::endCall() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        call_peers_.clear();
        for (auto& kv : call_sessions_)
            if (kv.second.isActive())
                kv.second.end(CallEndReason::LocalHangup, nowMs());
    }
    call_active_.store(false);
    audio_.clearRemotes();
    addLog("call", "Call ended");
}

void Engine::pollCallSessions(uint64_t now) {
    std::vector<std::string> timed_out;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = call_sessions_.begin(); it != call_sessions_.end();) {
            // Invite/connect deadlines end the session with reason Timeout.
            if (it->second.poll(now) && !it->second.isActive()) {
                call_peers_.erase(it->first);
                timed_out.push_back(it->first);
            }
            // Keep finished sessions around briefly so the UI can show the
            // outcome, then prune them.
            if (it->second.isTerminal() &&
                now > it->second.endedMs() + 5 * 60 * 1000) {
                it = call_sessions_.erase(it);
            } else {
                ++it;
            }
        }
        if (call_peers_.empty()) call_active_.store(false);
    }
    // addLog takes mutex_; log only after the lock scope above.
    for (const auto& guid : timed_out)
        addLog("call", "No answer from " + ellipsize(guid, 8));
}

CallState Engine::callState(const std::string& guid) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = call_sessions_.find(guid);
    return it == call_sessions_.end() ? CallState::Idle : it->second.state();
}

CallEndReason Engine::callEndReason(const std::string& guid) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = call_sessions_.find(guid);
    return it == call_sessions_.end() ? CallEndReason::None : it->second.reason();
}

std::vector<std::pair<std::string, CallState>> Engine::callSessions() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::pair<std::string, CallState>> out;
    out.reserve(call_sessions_.size());
    for (const auto& kv : call_sessions_)
        out.emplace_back(kv.first, kv.second.state());
    return out;
}

void Engine::setMuted(bool m) {
    muted_.store(m);
    audio_.setMuted(m);
}

void Engine::discoverNow() {
    if (!running_.load()) return;
    broadcastDiscover(PKT_DISCOVER);
    Account* me = store_.activeAccount();
    if (me) {
        const Settings cfg = settings();
        const auto q = buildPing(*me, seq_.fetch_add(1), PKT_LOBBY_QUERY);
        std::vector<std::string> targets{"255.255.255.255", "239.255.42.99"};
        for (const auto& ni : localInterfaces()) targets.push_back(ni.broadcast);
        for (const auto& t : targets) lobby_sock_.sendTo(t, cfg.lobby_port, q.data(), q.size());
    }
    addLog("net", "Manual discovery sweep requested");
}

std::vector<Peer> Engine::peers() const {
    std::vector<Peer> out;
    std::lock_guard<std::mutex> lock(mutex_);
    out.reserve(peers_.size());
    for (const auto& kv : peers_) {
        Peer p = kv.second;
        p.contact = store_.findContact(p.guid) != nullptr;
        if (p.avatar_b64.empty()) {
            if (const Contact* c = store_.findContact(p.guid)) p.avatar_b64 = c->avatar_b64;
        }
        out.push_back(std::move(p));
    }
    return out;
}

std::vector<Lobby> Engine::lobbies() const {
    std::vector<Lobby> out;
    std::lock_guard<std::mutex> lock(mutex_);
    out.reserve(lobbies_.size());
    for (const auto& kv : lobbies_) {
        Lobby l = kv.second;
        int members = 1;
        for (const auto& p : peers_)
            if (p.second.lobby_id == l.id && p.second.online) ++members;
        l.members = l.id == my_lobby_id_.load() ? members : std::max(l.members, members);
        l.joined = l.id == my_lobby_id_.load();
        out.push_back(std::move(l));
    }
    std::sort(out.begin(), out.end(), [](const Lobby& a, const Lobby& b) { return a.members > b.members; });
    return out;
}

std::vector<LogEntry> Engine::logs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::vector<LogEntry>(logs_.begin(), logs_.end());
}

std::vector<ChatMessage> Engine::threadMessages(const std::string& key) const {
    auto it = store_.history.find(key);
    if (it == store_.history.end()) return {};
    return it->second;
}

std::string Engine::currentThread() const {
    const uint32_t id = my_lobby_id_.load();
    if (id) return "lobby:" + std::to_string(id);
    return "global";
}

std::string Engine::myLobbyName() const {
    const uint32_t id = my_lobby_id_.load();
    if (!id) return std::string();
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = lobbies_.find(id);
    return it == lobbies_.end() ? std::string("Lobby") : it->second.name;
}

std::set<std::string> Engine::callPeers() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return call_peers_;
}

std::vector<std::string> Engine::callTargets() const {
    std::vector<std::string> out;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (call_active_.load()) {
            for (const auto& g : call_peers_) out.push_back(g);
        } else if (my_lobby_id_.load() != 0) {
            for (const auto& kv : peers_)
                if (kv.second.online && kv.second.lobby_id == my_lobby_id_.load()) out.push_back(kv.first);
        }
    }
    return out;
}

EngineStats Engine::stats() const {
    EngineStats s;
    s.tx_packets = tx_packets_.load();
    s.rx_packets = rx_packets_.load();
    s.tx_bytes = tx_bytes_.load();
    s.rx_bytes = rx_bytes_.load();
    s.sweep_threads = sweep_threads_.load();
    s.sweep_progress = sweep_progress_.load();
    s.sweep_total = sweep_total_.load();
    s.rtt_ms = rtt_ms_.load();
    s.net_running = running_.load();
    s.audio_running = audio_.running();
    s.hosting = hosting_.load();
    s.in_call = call_active_.load();
    s.local_ip = localIp();
    s.voice_frames_sent = voice_frames_sent_.load();
    s.voice_frames_recv = voice_frames_recv_.load();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        s.lobbies = static_cast<int>(lobbies_.size());
        for (const auto& kv : peers_)
            if (kv.second.online) ++s.peers_online;
        s.peers_known = static_cast<int>(peers_.size());
    }
    s.conn_state = !s.net_running ? "Offline" : (s.peers_online > 0 ? "Connected" : "Searching for peers");
    const IceStatus ice = ice_.status();
    s.ice_state = ice.stateName();
    s.ice_detail = ice.detail;
    s.public_ip = ice.public_ip;
    s.nat_type = ice.nat_type;
    s.ice_candidates = ice.candidate_count;
    s.ice_retry_at_ms = ice.next_retry_at_ms;
    s.ipv6_active = ice.using_ipv6;
    return s;
}

std::map<std::string, int> Engine::unread() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return unread_;
}

void Engine::markRead(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    unread_[key] = 0;
}

std::string Engine::localIp() const { return local_ip_; }

std::string Engine::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

bool Engine::peerOnline(const std::string& guid) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = peers_.find(guid);
    return it != peers_.end() && it->second.online;
}

std::string Engine::peerAvatar(const std::string& guid) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = peers_.find(guid);
    return it == peers_.end() ? std::string() : it->second.avatar_b64;
}

void Engine::addLog(const std::string& level, const std::string& msg) {
    std::lock_guard<std::mutex> lock(mutex_);
    LogEntry e;
    e.ts = nowSec();
    e.level = level;
    e.msg = msg;
    logs_.push_back(std::move(e));
    if (logs_.size() > 400) logs_.pop_front();
}

}  // namespace vc
