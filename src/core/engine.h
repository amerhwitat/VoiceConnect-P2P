// VoiceConnect P2P - engine: discovery, presence, lobbies, chat, voice sessions.
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "audio.h"
#include "call_session.h"
#include "ice.h"
#include "model.h"
#include "net.h"
#include "protocol.h"
#include "store.h"

namespace vc {

struct EngineStats {
    uint64_t tx_packets = 0, rx_packets = 0, tx_bytes = 0, rx_bytes = 0;
    int peers_online = 0, peers_known = 0, lobbies = 0;
    int sweep_threads = 0, sweep_progress = 0, sweep_total = 0;
    int rtt_ms = -1, loss_permille = 0;
    bool net_running = false, audio_running = false, hosting = false, in_call = false;
    std::string local_ip, conn_state = "Offline";
    std::string public_ip, nat_type, ice_state, ice_detail;
    int ice_candidates = 0;
    int64_t ice_retry_at_ms = 0;
    bool ipv6_active = false;
    uint64_t voice_frames_sent = 0, voice_frames_recv = 0;
};

class Engine {
public:
    Engine();
    ~Engine();

    bool init(std::string* error = nullptr);
    void shutdown();

    Store& store() { return store_; }
    Settings settings() const;
    void applySettings(const Settings& s);  // persists and rebinds sockets/audio

    void startServices();
    void stopServices();
    void restartServices() {
        stopServices();
        startServices();
    }
    bool servicesRunning() const { return running_.load(); }

    std::vector<AudioDeviceInfo> captureDevices() { return audio_.captureDevices(); }
    std::vector<AudioDeviceInfo> playbackDevices() { return audio_.playbackDevices(); }
    float micLevel() const { return audio_.micLevel(); }
    float remoteLevel() const { return audio_.remoteLevel(); }
    std::string audioCaptureName() const { return audio_.activeCaptureName(); }
    std::string audioPlaybackName() const { return audio_.activePlaybackName(); }

    // --- actions -------------------------------------------------------
    void sendText(const std::string& text, const std::string& targetGuid);
    void requestContactCard(const std::string& guid);
    void sendContactsTo(const std::string& guid);
    void addKnownPeer(const std::string& hostport);
    void removeKnownPeer(const std::string& hostport);
    bool hostLobby(const std::string& name, int maxMembers, bool open);
    bool joinLobby(uint32_t id);
    bool joinLobbyByHost(const std::string& guid);
    void leaveLobby();
    bool callPeer(const std::string& guid);
    bool callGroup();
    void endCall();
    void setMuted(bool m);
    void setDeafened(bool d) { deafened_.store(d); }
    bool muted() const { return muted_.load(); }
    bool deafened() const { return deafened_.load(); }
    void setPushToTalkActive(bool active) { ptt_active_.store(active); }
    void discoverNow();
    // NAT/ICE controls. Gathering never blocks the UI: partial host candidates
    // are published immediately and STUN failures degrade to LAN/direct mode
    // with automatic background retry.
    IceStatus iceStatus() const { return ice_.status(); }
    std::vector<IceCandidate> iceCandidates() const { return ice_.candidates(); }
    void retryIce() { ice_.retryNow(); }
    std::string publicIp() const { return ice_.status().public_ip; }

    // --- state ---------------------------------------------------------
    std::vector<Peer> peers() const;
    std::vector<Lobby> lobbies() const;
    std::vector<LogEntry> logs() const;
    std::vector<ChatMessage> threadMessages(const std::string& key) const;
    EngineStats stats() const;
    std::map<std::string, int> unread() const;
    void markRead(const std::string& key);
    uint32_t myLobbyId() const { return my_lobby_id_.load(); }
    std::string myLobbyName() const;
    bool hostingLobby() const { return hosting_.load(); }
    bool inCall() const { return call_active_.load(); }
    std::set<std::string> callPeers() const;
    // Explicit call lifecycle (see call_session.h): Idle/Inviting/Connecting/
    // Connected/Ended per peer, with timeout and end-reason accounting.
    CallState callState(const std::string& guid) const;
    CallEndReason callEndReason(const std::string& guid) const;
    std::vector<std::pair<std::string, CallState>> callSessions() const;
    std::string currentThread() const;
    std::string localIp() const;
    std::string lastError() const;
    bool peerOnline(const std::string& guid) const;
    std::string peerAvatar(const std::string& guid) const;

private:
    void addLog(const std::string& level, const std::string& msg);
    void netLoop();
    void audioLoop();
    void resolverLoop();
    void handlePacket(const std::string& ip, uint16_t port, const uint8_t* data, size_t size, bool voiceSocket);
    void handleDiscover(const std::string& ip, uint16_t port, const Packet& p);
    void handleLobbyAnnounce(const std::string& ip, uint16_t port, const Packet& p);
    void handleText(const std::string& ip, uint16_t port, const Packet& p);
    void handleContactCard(const std::string& ip, uint16_t port, const Packet& p);
    void handleAvatarChunk(const std::string& ip, const Packet& p);
    void handleVoice(const std::string& ip, const Packet& p);
    void tickDiscovery(uint64_t now);
    void broadcastDiscover(uint8_t type);
    void sendSweep();
    void sendToPeer(const std::string& guid, const std::vector<uint8_t>& data, bool voice = false);
    void sendAvatar(const std::string& guid);
    void requestAvatarIfNeeded(const std::string& guid, const Peer& peer);
    void mergePeer(const Peer& p);
    std::vector<std::string> callTargets() const;
    bool resolveEndpoint(const std::string& guid, std::string& ip, uint16_t& port) const;
    void pushOutgoing(const std::string& text, const std::string& thread);
    // Ends call sessions whose invite/connect deadline expired and prunes
    // long-finished sessions. Called from the network loop.
    void pollCallSessions(uint64_t now);

    Store store_;
    AudioEngine audio_;
    IceAgent ice_;
    mutable std::mutex settings_mutex_;
    Settings settings_;

    mutable std::mutex mutex_;  // peers_, lobbies_, logs_, unread_, call_peers_
    std::map<std::string, Peer> peers_;
    std::map<uint32_t, Lobby> lobbies_;
    std::deque<LogEntry> logs_;
    std::map<std::string, int> unread_;
    std::set<std::string> call_peers_;
    // One lifecycle session per called peer; guarded by mutex_.
    std::map<std::string, CallSession> call_sessions_;
    std::string last_error_;

    std::atomic<bool> running_{false};
    std::atomic<bool> hosting_{false};
    std::atomic<bool> call_active_{false};
    std::atomic<bool> muted_{false};
    std::atomic<bool> deafened_{false};
    std::atomic<bool> ptt_active_{false};
    std::atomic<uint32_t> my_lobby_id_{0};
    std::atomic<uint64_t> tx_packets_{0}, rx_packets_{0}, tx_bytes_{0}, rx_bytes_{0};
    std::atomic<uint64_t> voice_frames_sent_{0}, voice_frames_recv_{0};
    std::atomic<int> sweep_threads_{0}, sweep_progress_{0}, sweep_total_{0};
    std::atomic<int> rtt_ms_{-1};
    std::atomic<uint32_t> seq_{1};
    std::atomic<uint64_t> started_ms_{0};

    UdpSocket disco_sock_, lobby_sock_, voice_sock_;
    std::thread net_thread_, audio_thread_, resolver_thread_;
    std::vector<std::pair<std::string, uint16_t>> resolved_targets_;
    std::string local_ip_ = "127.0.0.1";

    mutable std::mutex avatar_mutex_;
    struct AvatarRx {
        std::string data;
        std::vector<bool> got;
        size_t received = 0;
        uint64_t started_ms = 0;
    };
    std::map<std::string, AvatarRx> avatar_rx_;
    std::map<std::string, uint64_t> avatar_requested_ms_;

    struct ResolvedPeer {
        std::string host;
        uint16_t port = 0;
        uint64_t resolved_ms = 0;
        std::vector<std::string> ips;
    };
    mutable std::mutex resolve_mutex_;
    std::vector<ResolvedPeer> resolved_;
};

}  // namespace vc
