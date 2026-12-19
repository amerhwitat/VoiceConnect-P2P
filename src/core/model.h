// VoiceConnect P2P - persistent data model (accounts, contacts, peers, lobbies,
// chat history, settings) with JSON (de)serialisation.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "json.h"

namespace vc {

struct Account {
    std::string guid;
    std::string nickname;      // display name, unique via "#<guid8>" tag
    std::string tag;           // 8 hex chars derived from guid
    std::string avatar_b64;    // PNG, empty -> identicon
    int64_t created = 0;
    int64_t last_used = 0;

    std::string uniqueName() const { return nickname + "#" + tag; }

    Json toJson() const {
        Json j = Json::object();
        j.set("guid", guid);
        j.set("nickname", nickname);
        j.set("tag", tag);
        j.set("avatar", avatar_b64);
        j.set("created", created);
        j.set("last_used", last_used);
        return j;
    }
    static Account fromJson(const Json& j) {
        Account a;
        a.guid = j.getString("guid");
        a.nickname = j.getString("nickname");
        a.tag = j.getString("tag");
        if (a.tag.empty() && !a.guid.empty()) a.tag = shortGuidOf(a.guid);
        a.avatar_b64 = j.getString("avatar");
        a.created = j.getInt("created");
        a.last_used = j.getInt("last_used");
        return a;
    }
    static std::string shortGuidOf(const std::string& guid);
};

struct Contact {
    std::string guid;
    std::string nickname;
    std::string avatar_b64;
    std::string ip;
    uint16_t voice_port = 0;
    uint16_t presence_port = 0;
    std::string note;
    bool favorite = false;
    bool trusted = false;
    int64_t last_seen = 0;
    int64_t added = 0;

    Json toJson() const {
        Json j = Json::object();
        j.set("guid", guid);
        j.set("nickname", nickname);
        j.set("avatar", avatar_b64);
        j.set("ip", ip);
        j.set("voice_port", voice_port);
        j.set("presence_port", presence_port);
        j.set("note", note);
        j.set("favorite", favorite);
        j.set("trusted", trusted);
        j.set("last_seen", last_seen);
        j.set("added", added);
        return j;
    }
    static Contact fromJson(const Json& j) {
        Contact c;
        c.guid = j.getString("guid");
        c.nickname = j.getString("nickname");
        c.avatar_b64 = j.getString("avatar");
        c.ip = j.getString("ip");
        c.voice_port = static_cast<uint16_t>(j.getInt("voice_port"));
        c.presence_port = static_cast<uint16_t>(j.getInt("presence_port"));
        c.note = j.getString("note");
        c.favorite = j.getBool("favorite");
        c.trusted = j.getBool("trusted");
        c.last_seen = j.getInt("last_seen");
        c.added = j.getInt("added");
        return c;
    }
};

struct Peer {
    std::string guid;
    std::string nickname;
    std::string avatar_b64;
    std::string ip;
    uint16_t voice_port = 0;
    uint16_t presence_port = 0;
    uint32_t lobby_id = 0;
    uint64_t last_seen_ms = 0;
    int rtt_ms = -1;
    bool online = false;
    bool in_call = false;
    bool is_server = false;
    int loss_permille = 0;
    uint64_t packets_rx = 0;
    bool contact = false;
};

struct Lobby {
    uint32_t id = 0;
    std::string name;
    std::string host_guid;
    std::string host_nickname;
    std::string ip;
    uint16_t port = 0;
    int members = 1;
    int max_members = 16;
    bool open = true;
    bool joined = false;
    uint64_t last_seen_ms = 0;
};

struct ChatMessage {
    std::string from_guid;
    std::string from_nick;
    std::string to;        // guid, lobby id as "#<id>" or "global"
    std::string text;
    int64_t ts = 0;
    bool outgoing = false;
    bool system = false;

    Json toJson() const {
        Json j = Json::object();
        j.set("from_guid", from_guid);
        j.set("from_nick", from_nick);
        j.set("to", to);
        j.set("text", text);
        j.set("ts", ts);
        j.set("outgoing", outgoing);
        j.set("system", system);
        return j;
    }
    static ChatMessage fromJson(const Json& j) {
        ChatMessage m;
        m.from_guid = j.getString("from_guid");
        m.from_nick = j.getString("from_nick");
        m.to = j.getString("to");
        m.text = j.getString("text");
        m.ts = j.getInt("ts");
        m.outgoing = j.getBool("outgoing");
        m.system = j.getBool("system");
        return m;
    }
};

struct Settings {
    uint16_t voice_port = 43000;
    uint16_t discovery_port = 43100;
    uint16_t lobby_port = 43110;
    uint16_t presence_port = 43100;

    bool use_broadcast = true;
    bool use_multicast = true;
    bool use_subnet_sweep = true;
    bool use_bootstrap = true;
    bool auto_discover = true;
    int sweep_threads = 0;  // 0 = hardware_concurrency
    std::vector<std::string> bootstrap_servers{"bootstrap.voiceconnect.app:43100"};
    std::vector<std::string> known_peers;

    std::string renderer = "auto";  // auto | opengl | directx
    int window_width = 1440;
    int window_height = 900;
    bool vsync = true;
    float ui_scale = 1.0f;
    int accent = 0;

    std::string proxy_type = "none";  // none | http | socks5
    std::string proxy_host;
    uint16_t proxy_port = 8080;
    std::string proxy_user;
    std::string proxy_pass;

    int capture_device = -1;
    int playback_device = -1;
    float mic_gain = 1.0f;
    float speaker_gain = 1.0f;
    float noise_gate = 0.015f;
    bool push_to_talk = false;
    bool auto_answer = false;
    bool remember_peers = false;  // opt-in local endpoint cache; never a trust grant
    bool smart_learning_enabled = false;  // opt-in aggregate counts only
    int opus_bitrate_kbps = 0;  // reserved

    // Addressing policy: "ipv4" (default), "ipv6", or "auto" (IPv4 first,
    // IPv6 only when no IPv4 interface is usable).
    std::string ip_family = "ipv4";
    // Legacy plaintext VCHM compatibility is disabled by default. Enabling it is
    // an explicit downgrade for controlled interoperability testing only.
    bool allow_legacy_plaintext = false;
    // Empty signaling means LAN/peer-to-peer discovery only. A hosted
    // wss:// endpoint is optional; the previous hard-coded default pointed at
    // a domain that does not resolve and caused connection timeouts.
    std::string signaling_url;
    std::string stun_server = "stun.l.google.com:19302";
    std::string turn_server;  // optional relay, e.g. turn:host:3478
    std::vector<std::string> stun_servers{"stun.l.google.com:19302", "stun1.l.google.com:19302",
                                          "stun.cloudflare.com:3478"};

    Json toJson() const {
        Json j = Json::object();
        j.set("voice_port", voice_port);
        j.set("discovery_port", discovery_port);
        j.set("lobby_port", lobby_port);
        j.set("presence_port", presence_port);
        j.set("use_broadcast", use_broadcast);
        j.set("use_multicast", use_multicast);
        j.set("use_subnet_sweep", use_subnet_sweep);
        j.set("use_bootstrap", use_bootstrap);
        j.set("auto_discover", auto_discover);
        j.set("sweep_threads", sweep_threads);
        Json bs = Json::array();
        for (const auto& s : bootstrap_servers) bs.push(Json(s));
        j.set("bootstrap_servers", bs);
        Json kp = Json::array();
        for (const auto& s : known_peers) kp.push(Json(s));
        j.set("known_peers", kp);
        j.set("renderer", renderer);
        j.set("window_width", window_width);
        j.set("window_height", window_height);
        j.set("vsync", vsync);
        j.set("ui_scale", ui_scale);
        j.set("accent", accent);
        j.set("proxy_type", proxy_type);
        j.set("proxy_host", proxy_host);
        j.set("proxy_port", proxy_port);
        j.set("proxy_user", proxy_user);
        j.set("proxy_pass", proxy_pass);
        j.set("capture_device", capture_device);
        j.set("playback_device", playback_device);
        j.set("mic_gain", mic_gain);
        j.set("speaker_gain", speaker_gain);
        j.set("noise_gate", noise_gate);
        j.set("push_to_talk", push_to_talk);
        j.set("auto_answer", auto_answer);
        j.set("remember_peers", remember_peers);
        j.set("smart_learning_enabled", smart_learning_enabled);
        j.set("signaling_url", signaling_url);
        j.set("ip_family", ip_family);
        j.set("allow_legacy_plaintext", allow_legacy_plaintext);
        j.set("stun_server", stun_server);
        j.set("turn_server", turn_server);
        Json stun = Json::array();
        for (const auto& s : stun_servers) stun.push(Json(s));
        j.set("stun_servers", stun);
        return j;
    }
    static Settings fromJson(const Json& j) {
        Settings s;
        if (j.isNull()) return s;
        s.voice_port = static_cast<uint16_t>(j.getInt("voice_port", s.voice_port));
        s.discovery_port = static_cast<uint16_t>(j.getInt("discovery_port", s.discovery_port));
        s.lobby_port = static_cast<uint16_t>(j.getInt("lobby_port", s.lobby_port));
        s.presence_port = static_cast<uint16_t>(j.getInt("presence_port", s.presence_port));
        s.use_broadcast = j.getBool("use_broadcast", s.use_broadcast);
        s.use_multicast = j.getBool("use_multicast", s.use_multicast);
        s.use_subnet_sweep = j.getBool("use_subnet_sweep", s.use_subnet_sweep);
        s.use_bootstrap = j.getBool("use_bootstrap", s.use_bootstrap);
        s.auto_discover = j.getBool("auto_discover", s.auto_discover);
        s.sweep_threads = static_cast<int>(j.getInt("sweep_threads", s.sweep_threads));
        if (j.has("bootstrap_servers")) {
            s.bootstrap_servers.clear();
            for (const auto& e : j["bootstrap_servers"].elements()) s.bootstrap_servers.push_back(e.asString());
        }
        if (j.has("known_peers")) {
            s.known_peers.clear();
            for (const auto& e : j["known_peers"].elements()) s.known_peers.push_back(e.asString());
        }
        s.renderer = j.getString("renderer", s.renderer);
        s.window_width = static_cast<int>(j.getInt("window_width", s.window_width));
        s.window_height = static_cast<int>(j.getInt("window_height", s.window_height));
        s.vsync = j.getBool("vsync", s.vsync);
        s.ui_scale = static_cast<float>(j.getDouble("ui_scale", s.ui_scale));
        s.accent = static_cast<int>(j.getInt("accent", s.accent));
        s.proxy_type = j.getString("proxy_type", s.proxy_type);
        s.proxy_host = j.getString("proxy_host", s.proxy_host);
        s.proxy_port = static_cast<uint16_t>(j.getInt("proxy_port", s.proxy_port));
        s.proxy_user = j.getString("proxy_user", s.proxy_user);
        s.proxy_pass = j.getString("proxy_pass", s.proxy_pass);
        s.capture_device = static_cast<int>(j.getInt("capture_device", s.capture_device));
        s.playback_device = static_cast<int>(j.getInt("playback_device", s.playback_device));
        s.mic_gain = static_cast<float>(j.getDouble("mic_gain", s.mic_gain));
        s.speaker_gain = static_cast<float>(j.getDouble("speaker_gain", s.speaker_gain));
        s.noise_gate = static_cast<float>(j.getDouble("noise_gate", s.noise_gate));
        s.push_to_talk = j.getBool("push_to_talk", s.push_to_talk);
        s.auto_answer = j.getBool("auto_answer", s.auto_answer);
        s.remember_peers = j.getBool("remember_peers", s.remember_peers);
        s.smart_learning_enabled = j.getBool("smart_learning_enabled", s.smart_learning_enabled);
        s.signaling_url = j.getString("signaling_url", s.signaling_url);
        s.stun_server = j.getString("stun_server", s.stun_server);
        s.turn_server = j.getString("turn_server", s.turn_server);
        s.ip_family = j.getString("ip_family", s.ip_family);
        s.allow_legacy_plaintext = j.getBool("allow_legacy_plaintext", false);
        if (j.has("stun_servers")) {
            s.stun_servers.clear();
            for (const auto& e : j["stun_servers"].elements()) s.stun_servers.push_back(e.asString());
            if (s.stun_servers.empty()) s.stun_servers.push_back(s.stun_server);
        } else if (!s.stun_server.empty()) {
            s.stun_servers.assign(1, s.stun_server);
        }
        return s;
    }
};

struct SmartProfile {
    uint64_t chat_sent = 0;
    uint64_t calls_started = 0;
    uint64_t rooms_hosted = 0;
    int64_t updated = 0;
};

struct LogEntry {
    int64_t ts = 0;
    std::string level;  // info | warn | error | net
    std::string msg;
};

}  // namespace vc
