#include "ice_transport.h"

#include <algorithm>
#include <array>
#include <mutex>
#include <utility>

#include <juice/juice.h>

namespace vc {
namespace {
bool isRelayCandidate(const std::string& candidate) {
    return candidate.find(" typ relay") != std::string::npos ||
           candidate.find(" typ RELAY") != std::string::npos;
}

std::string relayOnlySdp(const std::string& sdp) {
    std::string output;
    size_t offset = 0;
    while (offset < sdp.size()) {
        const size_t end = sdp.find('\n', offset);
        const size_t length = (end == std::string::npos ? sdp.size() : end) - offset;
        std::string line = sdp.substr(offset, length);
        if (line.rfind("a=candidate:", 0) != 0 || isRelayCandidate(line)) {
            output += line;
            if (end != std::string::npos) output += '\n';
        }
        if (end == std::string::npos) break;
        offset = end + 1;
    }
    return output;
}

IceTransportState fromJuiceState(juice_state_t state) {
    switch (state) {
        case JUICE_STATE_GATHERING: return IceTransportState::Gathering;
        case JUICE_STATE_CONNECTING: return IceTransportState::Connecting;
        case JUICE_STATE_CONNECTED: return IceTransportState::Connected;
        case JUICE_STATE_COMPLETED: return IceTransportState::Completed;
        case JUICE_STATE_FAILED: return IceTransportState::Failed;
        case JUICE_STATE_DISCONNECTED:
        default: return IceTransportState::Disconnected;
    }
}
} // namespace

struct IceTransport::Impl {
    struct TurnStorage {
        std::string host;
        std::string username;
        std::string password;
        uint16_t port = 3478;
    };

    explicit Impl(const IceTransportConfig& input) : relay_only(input.relay_only) {
        turns.reserve(input.turn_servers.size());
        for (const auto& server : input.turn_servers) {
            if (server.host.empty() || server.port == 0 ||
                server.username.empty() || server.password.empty()) {
                continue;
            }
            turns.push_back({server.host, server.username, server.password, server.port});
        }
        turn_api.reserve(turns.size());
        for (const auto& server : turns) {
            juice_turn_server_t item{};
            item.host = server.host.c_str();
            item.username = server.username.c_str();
            item.password = server.password.c_str();
            item.port = server.port;
            turn_api.push_back(item);
        }

        juice_config_t config{};
        config.concurrency_mode = JUICE_CONCURRENCY_MODE_THREAD;
        config.stun_server_host = input.stun_host.empty() ? nullptr : input.stun_host.c_str();
        config.stun_server_port = input.stun_host.empty() ? 0 : input.stun_port;
        config.turn_servers = turn_api.empty() ? nullptr : turn_api.data();
        config.turn_servers_count = static_cast<int>(turn_api.size());
        config.bind_address = input.bind_address.empty() ? nullptr : input.bind_address.c_str();
        config.local_port_range_begin = input.local_port_range_begin;
        config.local_port_range_end = input.local_port_range_end;
        config.cb_state_changed = &Impl::onState;
        config.cb_candidate = &Impl::onCandidate;
        config.cb_gathering_done = &Impl::onGatheringDone;
        config.cb_recv = &Impl::onData;
        config.user_ptr = this;
        agent = juice_create(&config);
    }

    ~Impl() {
        if (agent) juice_destroy(agent);
        agent = nullptr;
    }

    static void onState(juice_agent_t*, juice_state_t value, void* user) {
        auto* self = static_cast<Impl*>(user);
        if (!self) return;
        StateCallback callback;
        {
            std::lock_guard<std::mutex> lock(self->mutex);
            self->current_state = fromJuiceState(value);
            callback = self->state_callback;
        }
        if (callback) callback(fromJuiceState(value));
    }

    static void onCandidate(juice_agent_t*, const char* candidate, void* user) {
        auto* self = static_cast<Impl*>(user);
        if (!self || !candidate) return;
        std::string copy(candidate);
        if (self->relay_only && !isRelayCandidate(copy)) return;
        CandidateCallback callback;
        {
            std::lock_guard<std::mutex> lock(self->mutex);
            self->candidates.push_back(copy);
            callback = self->candidate_callback;
        }
        if (callback) callback(copy);
    }

    static void onGatheringDone(juice_agent_t*, void*) {}

    static void onData(juice_agent_t*, const char* data, size_t size, void* user) {
        auto* self = static_cast<Impl*>(user);
        if (!self || (!data && size)) return;
        DataCallback callback;
        {
            std::lock_guard<std::mutex> lock(self->mutex);
            callback = self->data_callback;
        }
        if (callback) callback(reinterpret_cast<const uint8_t*>(data), size);
    }

    juice_agent_t* agent = nullptr;
    bool relay_only = false;
    std::vector<TurnStorage> turns;
    std::vector<juice_turn_server_t> turn_api;
    mutable std::mutex mutex;
    IceTransportState current_state = IceTransportState::Disconnected;
    std::vector<std::string> candidates;
    StateCallback state_callback;
    CandidateCallback candidate_callback;
    DataCallback data_callback;
};

IceTransport::IceTransport(const IceTransportConfig& config)
    : impl_(std::make_unique<Impl>(config)) {}
IceTransport::~IceTransport() = default;

bool IceTransport::valid() const { return impl_ && impl_->agent; }

bool IceTransport::gatherCandidates() {
    return valid() && juice_gather_candidates(impl_->agent) == JUICE_ERR_SUCCESS;
}

bool IceTransport::getLocalDescription(std::string& sdp) const {
    sdp.clear();
    if (!valid()) return false;
    std::array<char, JUICE_MAX_SDP_STRING_LEN> buffer{};
    const int result = juice_get_local_description(impl_->agent, buffer.data(), buffer.size());
    if (result < JUICE_ERR_SUCCESS) return false;
    sdp = impl_->relay_only ? relayOnlySdp(buffer.data()) : std::string(buffer.data());
    return !sdp.empty();
}

bool IceTransport::setRemoteDescription(const std::string& sdp) {
    if (!valid() || sdp.empty()) return false;
    const std::string filtered = impl_->relay_only ? relayOnlySdp(sdp) : sdp;
    return juice_set_remote_description(impl_->agent, filtered.c_str()) == JUICE_ERR_SUCCESS;
}

bool IceTransport::addRemoteCandidate(const std::string& candidate) {
    if (!valid() || candidate.empty()) return false;
    if (impl_->relay_only && !isRelayCandidate(candidate)) return false;
    return juice_add_remote_candidate(impl_->agent, candidate.c_str()) == JUICE_ERR_SUCCESS;
}

bool IceTransport::setRemoteGatheringDone() {
    return valid() && juice_set_remote_gathering_done(impl_->agent) == JUICE_ERR_SUCCESS;
}

bool IceTransport::send(const void* data, size_t size) {
    if (!valid() || !data || size == 0) return false;
    if (impl_->relay_only && !relayReady()) return false;
    return juice_send(impl_->agent, static_cast<const char*>(data), size) == JUICE_ERR_SUCCESS;
}

IceTransportState IceTransport::state() const {
    if (!valid()) return IceTransportState::Failed;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->current_state;
}

bool IceTransport::selectedCandidates(std::string& local, std::string& remote) const {
    local.clear();
    remote.clear();
    if (!valid()) return false;
    std::array<char, JUICE_MAX_CANDIDATE_SDP_STRING_LEN> local_buffer{};
    std::array<char, JUICE_MAX_CANDIDATE_SDP_STRING_LEN> remote_buffer{};
    if (juice_get_selected_candidates(impl_->agent, local_buffer.data(), local_buffer.size(),
                                      remote_buffer.data(), remote_buffer.size()) != JUICE_ERR_SUCCESS) {
        return false;
    }
    local.assign(local_buffer.data());
    remote.assign(remote_buffer.data());
    return !local.empty() && !remote.empty();
}

bool IceTransport::relayReady() const {
    if (!valid() || !impl_->relay_only ||
        (state() != IceTransportState::Connected && state() != IceTransportState::Completed)) {
        return false;
    }
    std::string local;
    std::string remote;
    return selectedCandidates(local, remote) &&
           isRelayCandidate(local) && isRelayCandidate(remote);
}

void IceTransport::setStateCallback(StateCallback callback) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->state_callback = std::move(callback);
}
void IceTransport::setCandidateCallback(CandidateCallback callback) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->candidate_callback = std::move(callback);
}
void IceTransport::setDataCallback(DataCallback callback) {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->data_callback = std::move(callback);
}

} // namespace vc
