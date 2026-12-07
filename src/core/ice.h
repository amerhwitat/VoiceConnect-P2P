// VoiceConnect P2P - ICE-style NAT traversal (STUN discovery, candidate
// gathering, NAT classification) with bounded timeouts, automatic retry and
// an IPv4-first addressing policy.
//
// The historical failure mode this module removes: a single STUN/TURN query
// with a short deadline left the UI stuck on
//   "ICE gathering timed out. Check network access and retry."
// Gathering is now incremental: host candidates are available immediately,
// server-reflexive candidates are added as they arrive, a soft deadline
// publishes partial results, and failures are retried in the background with
// exponential backoff. A failure is never terminal while the host still has a
// usable interface: the session simply runs in direct/LAN mode.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "net.h"

namespace vc {

enum class IceCandidateType { Host, ServerReflexive, PeerReflexive, Relay };

enum class IceState {
    Idle,       // not started
    Gathering,  // probing STUN/TURN servers
    Ready,      // public mapping discovered
    Degraded,   // LAN/direct only, retrying in the background
    Failed      // no usable interface at all
};

struct IceCandidate {
    IceCandidateType type = IceCandidateType::Host;
    std::string foundation;
    std::string address;
    uint16_t port = 0;
    uint32_t priority = 0;
    std::string iface;
    bool ipv6 = false;

    const char* typeName() const;
    std::string toString() const;
};

struct IceConfig {
    // Public STUN servers. Any host:port or stun:host:port form is accepted.
    std::vector<std::string> stun_servers{
        "stun.l.google.com:19302",
        "stun1.l.google.com:19302",
        "stun.cloudflare.com:3478",
    };
    std::string turn_server;   // optional; reported, allocation is not attempted
    uint16_t transport_port = 0;  // voice port advertised in host candidates
    bool prefer_ipv4 = true;
    bool allow_ipv6_fallback = true;
    int soft_deadline_ms = 2500;   // publish partials, keep gathering
    int hard_deadline_ms = 7000;   // per round ceiling
    int per_server_timeout_ms = 1200;
    int max_rounds = 3;
    int retry_base_ms = 4000;      // backoff: 4s, 8s, 16s ... capped at 30s
};

struct IceStatus {
    IceState state = IceState::Idle;
    std::string detail = "Not started";
    std::string public_ip;
    std::string local_ip;
    uint16_t mapped_port = 0;
    uint16_t local_port = 0;
    bool port_preserving = false;
    std::string nat_type = "unknown";  // open | cone | symmetric | blocked | unknown
    bool using_ipv6 = false;
    int rounds = 0;
    int candidate_count = 0;
    int64_t next_retry_at_ms = 0;  // absolute monotonic ms, 0 = no retry pending
    int64_t updated_at_ms = 0;

    bool has_public_mapping() const { return state == IceState::Ready && !public_ip.empty(); }
    const char* stateName() const;
};

class IceAgent {
public:
    IceAgent();
    ~IceAgent();

    IceAgent(const IceAgent&) = delete;
    IceAgent& operator=(const IceAgent&) = delete;

    void setConfig(const IceConfig& cfg);
    IceConfig config() const;

    void start();
    void stop();
    void retryNow();

    IceStatus status() const;
    std::vector<IceCandidate> candidates() const;

    // --- pure helpers (unit tested, no sockets) --------------------------
    static std::vector<uint8_t> buildBindingRequest(const uint8_t transaction[12]);
    static bool parseBindingResponse(const uint8_t* data, size_t size, const uint8_t transaction[12],
                                     std::string& ip, uint16_t& port, std::string* error = nullptr);
    static uint32_t candidatePriority(IceCandidateType type, int localPreference, int component = 1);
    static bool splitServerSpec(const std::string& spec, std::string& host, uint16_t& port);
    static std::string classifyNat(bool mapped, bool portPreserving, bool open, int distinctMappings);

private:
    struct Mapped {
        std::string server;
        std::string ip;
        uint16_t port = 0;
    };

    void worker();
    void gatherRound(std::vector<IceCandidate>& out, std::vector<Mapped>& mappings, bool ipv6);
    bool probeFamily(std::vector<IceCandidate>& out, std::vector<Mapped>& mappings, int family, int timeout_ms);
    void publish(IceState state, const std::string& detail, const std::vector<IceCandidate>& cands,
                 const std::vector<Mapped>& mappings);

    mutable std::mutex mutex_;
    mutable std::mutex config_mutex_;
    IceConfig config_;
    IceStatus status_;
    std::vector<IceCandidate> candidates_;

    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> retry_requested_{false};
    std::condition_variable wake_;
    std::mutex wake_mutex_;
};

}  // namespace vc
