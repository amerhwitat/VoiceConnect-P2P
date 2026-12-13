// VoiceConnect P2P - libjuice-backed ICE/UDP transport adapter.
// libjuice is an MPL-2.0 dependency; see THIRD_PARTY_NOTICES.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vc {

// libjuice's client adapter currently configures UDP TURN host/port only; it does
// not expose TURN-over-TLS/TCP selection through this wrapper.
struct IceTurnServer {
    std::string host;
    uint16_t port = 3478;
    std::string username;
    std::string password; // short-lived credential; never persist or log
};

struct IceTransportConfig {
    std::string stun_host;
    uint16_t stun_port = 3478;
    std::vector<IceTurnServer> turn_servers;
    std::string bind_address;
    uint16_t local_port_range_begin = 0;
    uint16_t local_port_range_end = 0;
    // Enforce relay-only media: non-relay candidates are neither signaled nor accepted,
    // and send() remains blocked until the selected pair is relay/relay.
    bool relay_only = false;
};

enum class IceTransportState {
    Disconnected, Gathering, Connecting, Connected, Completed, Failed
};

class IceTransport {
public:
    using StateCallback = std::function<void(IceTransportState)>;
    using CandidateCallback = std::function<void(const std::string&)>;
    using DataCallback = std::function<void(const uint8_t*, size_t)>;

    explicit IceTransport(const IceTransportConfig& config);
    ~IceTransport();

    IceTransport(const IceTransport&) = delete;
    IceTransport& operator=(const IceTransport&) = delete;
    IceTransport(IceTransport&&) = delete;
    IceTransport& operator=(IceTransport&&) = delete;

    bool valid() const;
    bool gatherCandidates();
    bool getLocalDescription(std::string& sdp) const;
    bool setRemoteDescription(const std::string& sdp);
    bool addRemoteCandidate(const std::string& candidate);
    bool setRemoteGatheringDone();
    bool send(const void* data, size_t size);
    IceTransportState state() const;
    bool selectedCandidates(std::string& local, std::string& remote) const;
    bool relayReady() const;

    void setStateCallback(StateCallback callback);
    void setCandidateCallback(CandidateCallback callback);
    void setDataCallback(DataCallback callback);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace vc
