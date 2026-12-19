// VoiceConnect P2P - group call roster with explicit consent gating.
//
// Implements the scaffolded group-and-screen-sharing feature gate as a pure
// model: capacity limits, open/closed admission, host approval for closed
// sessions, host-only moderation (mute / mute-all / evict), host migration
// when the host leaves, pending-request expiry, and session close when the
// last member leaves. Transport and media are handled elsewhere; every rule
// here is unit-tested without a network.
#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace vc {

enum class JoinOutcome {
    Admitted,          // joined the roster immediately
    PendingApproval,   // waiting for a host decision
    RejectedFull,      // roster at capacity
    RejectedClosed,    // closed session; only the host may admit
    RejectedDuplicate, // already a member or already pending
    RejectedNoSession, // no active group call
};

const char* toString(JoinOutcome outcome);

struct GroupMember {
    std::string guid;
    bool host = false;
    bool muted = false;
    uint64_t joined_ms = 0;
};

class GroupCall {
public:
    // Pending requests expire if the host does not decide in time.
    static constexpr uint64_t kPendingTimeoutMs = 20000;
    static constexpr size_t kDefaultMaxMembers = 8;

    // Host starts the session and becomes the first member. Returns false
    // when a session is already active or the host guid is empty.
    bool create(const std::string& host_guid, size_t max_members, bool open,
                uint64_t now_ms);
    // Explicit teardown (local user action or session expiry only).
    bool close();

    JoinOutcome requestJoin(const std::string& guid, uint64_t now_ms);
    // Host admits a pending request; fails when the roster is full.
    bool approve(const std::string& actor, const std::string& guid,
                 uint64_t now_ms);
    // Host rejects a pending request.
    bool deny(const std::string& actor, const std::string& guid);
    // Member leaves; when the host leaves the next member is promoted, and
    // when the last member leaves the session closes.
    bool leave(const std::string& guid);
    // Host removes a member; the host cannot evict itself (use leave).
    bool evict(const std::string& actor, const std::string& guid);
    // Self-mute by the member, or any mute performed by the host.
    bool setMuted(const std::string& guid, bool muted, const std::string& actor);
    // Host-only mute of every member.
    bool muteAll(bool muted, const std::string& actor);
    // Expires overdue pending requests; returns how many were dropped.
    size_t poll(uint64_t now_ms);

    bool active() const;
    bool isOpen() const;
    size_t maxMembers() const;
    std::string host() const;
    // Members excluding pending requests.
    size_t size() const;
    std::vector<GroupMember> roster() const;
    std::vector<std::string> pending() const;
    bool isMember(const std::string& guid) const;

private:
    mutable std::mutex mutex_;
    bool active_ = false;
    bool open_ = false;
    size_t max_members_ = kDefaultMaxMembers;
    std::string host_;
    std::vector<GroupMember> members_;  // join order
    std::vector<std::pair<std::string, uint64_t>> pending_;  // guid, requested_ms
};

}  // namespace vc
