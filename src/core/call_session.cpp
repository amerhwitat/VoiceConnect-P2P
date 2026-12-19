// VoiceConnect P2P - call lifecycle state machine implementation.
#include "call_session.h"

namespace vc {

const char* toString(CallState state) {
    switch (state) {
        case CallState::Idle: return "Idle";
        case CallState::Inviting: return "Inviting";
        case CallState::Connecting: return "Connecting";
        case CallState::Connected: return "Connected";
        case CallState::Ended: return "Ended";
    }
    return "Unknown";
}

const char* toString(CallEndReason reason) {
    switch (reason) {
        case CallEndReason::None: return "None";
        case CallEndReason::LocalHangup: return "LocalHangup";
        case CallEndReason::RemoteHangup: return "RemoteHangup";
        case CallEndReason::Declined: return "Declined";
        case CallEndReason::Timeout: return "Timeout";
        case CallEndReason::Failed: return "Failed";
        case CallEndReason::Superseded: return "Superseded";
    }
    return "Unknown";
}

bool CallSession::invite(const std::string& peer_guid, uint64_t now_ms,
                         uint64_t timeout_ms) {
    if (peer_guid.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != CallState::Idle && state_ != CallState::Ended) return false;
    state_ = CallState::Inviting;
    reason_ = CallEndReason::None;
    peer_ = peer_guid;
    started_ms_ = now_ms;
    connected_ms_ = 0;
    ended_ms_ = 0;
    deadline_ms_ = now_ms + (timeout_ms == 0 ? kInviteTimeoutMs : timeout_ms);
    return true;
}

bool CallSession::accept(uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != CallState::Inviting) return false;
    state_ = CallState::Connecting;
    deadline_ms_ = now_ms + kConnectTimeoutMs;
    return true;
}

bool CallSession::markConnected(uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != CallState::Inviting && state_ != CallState::Connecting)
        return false;
    state_ = CallState::Connected;
    connected_ms_ = now_ms;
    deadline_ms_ = 0;
    return true;
}

bool CallSession::endLocked(CallEndReason reason, uint64_t now_ms) {
    if (state_ == CallState::Idle || state_ == CallState::Ended) return false;
    state_ = CallState::Ended;
    reason_ = reason == CallEndReason::None ? CallEndReason::LocalHangup : reason;
    ended_ms_ = now_ms;
    deadline_ms_ = 0;
    return true;
}

bool CallSession::end(CallEndReason reason, uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    return endLocked(reason, now_ms);
}

bool CallSession::fail(CallEndReason reason, uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (reason == CallEndReason::None) reason = CallEndReason::Failed;
    return endLocked(reason, now_ms);
}

bool CallSession::poll(uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != CallState::Inviting && state_ != CallState::Connecting)
        return false;
    if (deadline_ms_ == 0 || now_ms < deadline_ms_) return false;
    return endLocked(CallEndReason::Timeout, now_ms);
}

CallState CallSession::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

CallEndReason CallSession::reason() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return reason_;
}

std::string CallSession::peer() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return peer_;
}

uint64_t CallSession::startedMs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return started_ms_;
}

uint64_t CallSession::connectedMs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_ms_;
}

uint64_t CallSession::endedMs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return ended_ms_;
}

bool CallSession::isActive() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_ == CallState::Inviting || state_ == CallState::Connecting ||
           state_ == CallState::Connected;
}

bool CallSession::isTerminal() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_ == CallState::Ended;
}

}  // namespace vc
