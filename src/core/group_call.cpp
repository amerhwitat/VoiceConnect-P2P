// VoiceConnect P2P - group call roster implementation.
#include "group_call.h"

namespace vc {

const char* toString(JoinOutcome outcome) {
    switch (outcome) {
        case JoinOutcome::Admitted: return "Admitted";
        case JoinOutcome::PendingApproval: return "PendingApproval";
        case JoinOutcome::RejectedFull: return "RejectedFull";
        case JoinOutcome::RejectedClosed: return "RejectedClosed";
        case JoinOutcome::RejectedDuplicate: return "RejectedDuplicate";
        case JoinOutcome::RejectedNoSession: return "RejectedNoSession";
    }
    return "Unknown";
}

bool GroupCall::create(const std::string& host_guid, size_t max_members,
                       bool open, uint64_t now_ms) {
    if (host_guid.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_) return false;
    active_ = true;
    open_ = open;
    max_members_ = max_members == 0 ? kDefaultMaxMembers : max_members;
    host_ = host_guid;
    members_.clear();
    pending_.clear();
    GroupMember host;
    host.guid = host_guid;
    host.host = true;
    host.joined_ms = now_ms;
    members_.push_back(host);
    return true;
}

bool GroupCall::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) return false;
    active_ = false;
    open_ = false;
    host_.clear();
    members_.clear();
    pending_.clear();
    return true;
}

JoinOutcome GroupCall::requestJoin(const std::string& guid, uint64_t now_ms) {
    if (guid.empty()) return JoinOutcome::RejectedNoSession;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) return JoinOutcome::RejectedNoSession;
    for (const auto& m : members_)
        if (m.guid == guid) return JoinOutcome::RejectedDuplicate;
    for (const auto& p : pending_)
        if (p.first == guid) return JoinOutcome::RejectedDuplicate;
    if (members_.size() >= max_members_) return JoinOutcome::RejectedFull;
    if (open_) {
        GroupMember m;
        m.guid = guid;
        m.joined_ms = now_ms;
        members_.push_back(m);
        return JoinOutcome::Admitted;
    }
    pending_.emplace_back(guid, now_ms);
    return JoinOutcome::PendingApproval;
}

bool GroupCall::approve(const std::string& actor, const std::string& guid,
                        uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_ || actor != host_) return false;
    auto it = pending_.end();
    for (auto i = pending_.begin(); i != pending_.end(); ++i)
        if (i->first == guid) { it = i; break; }
    if (it == pending_.end()) return false;
    if (members_.size() >= max_members_) return false;
    GroupMember m;
    m.guid = guid;
    m.joined_ms = now_ms;
    members_.push_back(m);
    pending_.erase(it);
    return true;
}

bool GroupCall::deny(const std::string& actor, const std::string& guid) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_ || actor != host_) return false;
    for (auto it = pending_.begin(); it != pending_.end(); ++it) {
        if (it->first == guid) {
            pending_.erase(it);
            return true;
        }
    }
    return false;
}

bool GroupCall::leave(const std::string& guid) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) return false;
    auto it = members_.end();
    for (auto i = members_.begin(); i != members_.end(); ++i)
        if (i->guid == guid) { it = i; break; }
    if (it == members_.end()) return false;
    const bool was_host = it->host;
    members_.erase(it);
    for (auto i = pending_.begin(); i != pending_.end();) {
        if (i->first == guid) i = pending_.erase(i);
        else ++i;
    }
    if (members_.empty()) {
        active_ = false;
        open_ = false;
        host_.clear();
        return true;
    }
    if (was_host) {
        // Promote the longest-standing remaining member.
        members_.front().host = true;
        host_ = members_.front().guid;
    }
    return true;
}

bool GroupCall::evict(const std::string& actor, const std::string& guid) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_ || actor != host_ || guid == host_) return false;
    for (auto it = members_.begin(); it != members_.end(); ++it) {
        if (it->guid == guid) {
            members_.erase(it);
            return true;
        }
    }
    return false;
}

bool GroupCall::setMuted(const std::string& guid, bool muted,
                         const std::string& actor) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) return false;
    if (actor != guid && actor != host_) return false;
    for (auto& m : members_) {
        if (m.guid == guid) {
            m.muted = muted;
            return true;
        }
    }
    return false;
}

bool GroupCall::muteAll(bool muted, const std::string& actor) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_ || actor != host_) return false;
    for (auto& m : members_) m.muted = muted;
    return true;
}

size_t GroupCall::poll(uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t expired = 0;
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (now_ms >= it->second + kPendingTimeoutMs) {
            it = pending_.erase(it);
            ++expired;
        } else {
            ++it;
        }
    }
    return expired;
}

bool GroupCall::active() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_;
}

bool GroupCall::isOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_ && open_;
}

size_t GroupCall::maxMembers() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return max_members_;
}

std::string GroupCall::host() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return host_;
}

size_t GroupCall::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return members_.size();
}

std::vector<GroupMember> GroupCall::roster() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return members_;
}

std::vector<std::string> GroupCall::pending() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    out.reserve(pending_.size());
    for (const auto& p : pending_) out.push_back(p.first);
    return out;
}

bool GroupCall::isMember(const std::string& guid) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& m : members_)
        if (m.guid == guid) return true;
    return false;
}

}  // namespace vc
