// VoiceConnect P2P - explicit 1:1 call lifecycle state machine.
//
// The engine historically tracked calls with a single bool plus a peer set.
// CallSession gives every call an auditable lifecycle:
//
//   Idle -> Inviting -> Connecting -> Connected -> Ended
//                  \-> Ended (Timeout/Failed/Declined...)
//
// Transitions are validated (illegal moves return false), the invite and
// connect phases have deadlines, and every terminal state records a reason.
// All methods are thread-safe; the engine and the UI read the same state.
#pragma once

#include <cstdint>
#include <mutex>
#include <string>

namespace vc {

enum class CallState {
    Idle = 0,   // no call
    Inviting,   // outgoing invite sent; waiting for the remote to answer
    Connecting, // remote answered; media path being established
    Connected,  // media observed in both directions
    Ended,      // terminal; reason recorded
};

enum class CallEndReason {
    None = 0,      // session still active
    LocalHangup,   // local user ended the call
    RemoteHangup,  // remote peer ended the call
    Declined,      // remote rejected the invite
    Timeout,       // no answer / no media before the deadline
    Failed,        // transport failure
    Superseded,    // lobby join/hosting replaced the call
};

const char* toString(CallState state);
const char* toString(CallEndReason reason);

class CallSession {
public:
    // Invite deadline: no answer within this window ends the call.
    static constexpr uint64_t kInviteTimeoutMs = 30000;
    // Connect deadline after accept(): media must arrive within this window.
    static constexpr uint64_t kConnectTimeoutMs = 15000;

    // Starts an outgoing invite. Valid from Idle or Ended only; a non-empty
    // peer guid is required. timeout_ms == 0 selects kInviteTimeoutMs.
    bool invite(const std::string& peer_guid, uint64_t now_ms,
                uint64_t timeout_ms = kInviteTimeoutMs);
    // Remote accepted over signalling: Inviting -> Connecting and arms the
    // connect deadline. Valid from Inviting only.
    bool accept(uint64_t now_ms);
    // First media observed from the peer: Inviting/Connecting -> Connected.
    // Valid from Inviting or Connecting only (idempotent once connected).
    bool markConnected(uint64_t now_ms);
    // Ends an active session. Valid from Inviting/Connecting/Connected.
    // reason None defaults to LocalHangup.
    bool end(CallEndReason reason, uint64_t now_ms);
    // Terminal failure from an active session. reason None defaults to Failed.
    bool fail(CallEndReason reason, uint64_t now_ms);
    // Deadline check for Inviting/Connecting; ends with Timeout when overdue.
    // Returns true when the state changed.
    bool poll(uint64_t now_ms);

    CallState state() const;
    CallEndReason reason() const;
    std::string peer() const;
    uint64_t startedMs() const;
    uint64_t connectedMs() const;
    uint64_t endedMs() const;
    // Inviting/Connecting/Connected.
    bool isActive() const;
    // Ended.
    bool isTerminal() const;

private:
    // Ends from an active state; returns false when not active.
    bool endLocked(CallEndReason reason, uint64_t now_ms);

    mutable std::mutex mutex_;
    CallState state_ = CallState::Idle;
    CallEndReason reason_ = CallEndReason::None;
    std::string peer_;
    uint64_t started_ms_ = 0;
    uint64_t connected_ms_ = 0;
    uint64_t ended_ms_ = 0;
    uint64_t deadline_ms_ = 0;  // invite/connect deadline; 0 when disarmed
};

}  // namespace vc
