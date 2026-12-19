#include "room_policy.h"

#include <algorithm>

namespace vc {
namespace {
bool validId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (unsigned char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return false;
    }
    return true;
}
RoomRole parseRole(const std::string& s) {
    if (s == "owner") return RoomRole::Owner;
    if (s == "moderator") return RoomRole::Moderator;
    return RoomRole::Member;
}
RoomMemberState parseState(const std::string& s) {
    if (s == "invited") return RoomMemberState::Invited;
    if (s == "active") return RoomMemberState::Active;
    if (s == "muted") return RoomMemberState::Muted;
    if (s == "banned") return RoomMemberState::Banned;
    return RoomMemberState::PendingApproval;
}
} // namespace

const char* roomRoleName(RoomRole role) {
    switch (role) {
        case RoomRole::Owner: return "owner";
        case RoomRole::Moderator: return "moderator";
        case RoomRole::Member: return "member";
    }
    return "member";
}
const char* roomMemberStateName(RoomMemberState state) {
    switch (state) {
        case RoomMemberState::Invited: return "invited";
        case RoomMemberState::PendingApproval: return "pending";
        case RoomMemberState::Active: return "active";
        case RoomMemberState::Muted: return "muted";
        case RoomMemberState::Banned: return "banned";
    }
    return "pending";
}

bool RoomPolicy::create(const std::string& roomId, const std::string& ownerId, uint32_t maxMembers) {
    if (!room_id_.empty() || !validId(roomId) || !validId(ownerId) || maxMembers < 2 || maxMembers > 256)
        return false;
    room_id_ = roomId;
    owner_id_ = ownerId;
    max_members_ = maxMembers;
    members_.push_back({ownerId, RoomRole::Owner, RoomMemberState::Active, 0, 0});
    return true;
}
RoomMember* RoomPolicy::findMutable(const std::string& id) {
    auto it = std::find_if(members_.begin(), members_.end(), [&](const RoomMember& m) { return m.peer_id == id; });
    return it == members_.end() ? nullptr : &*it;
}
const RoomMember* RoomPolicy::find(const std::string& id) const {
    auto it = std::find_if(members_.begin(), members_.end(), [&](const RoomMember& m) { return m.peer_id == id; });
    return it == members_.end() ? nullptr : &*it;
}
bool RoomPolicy::moderatorOrOwner(const std::string& id) const {
    const auto* m = find(id);
    return m && m->state == RoomMemberState::Active &&
           (m->role == RoomRole::Owner || m->role == RoomRole::Moderator);
}
bool RoomPolicy::outranks(const std::string& actor, const std::string& target) const {
    const auto* a = find(actor);
    const auto* t = find(target);
    if (!a || !t || a->state != RoomMemberState::Active || t->role == RoomRole::Owner) return false;
    return a->role == RoomRole::Owner || (a->role == RoomRole::Moderator && t->role == RoomRole::Member);
}
bool RoomPolicy::requestJoin(const std::string& id, int64_t now) {
    if (!validId(id) || id == owner_id_ ||
        std::find(banned_ids_.begin(), banned_ids_.end(), id) != banned_ids_.end()) return false;
    if (auto* existing = findMutable(id)) return existing->state == RoomMemberState::PendingApproval;
    if (members_.size() >= max_members_) return false;
    members_.push_back({id, RoomRole::Member, RoomMemberState::PendingApproval, now, 0});
    return true;
}
bool RoomPolicy::invite(const std::string& actor, const std::string& id) {
    if (!moderatorOrOwner(actor) || !validId(id) || id == owner_id_ ||
        std::find(banned_ids_.begin(), banned_ids_.end(), id) != banned_ids_.end()) return false;
    if (auto* existing = findMutable(id)) return false;
    if (members_.size() >= max_members_) return false;
    members_.push_back({id, RoomRole::Member, RoomMemberState::Invited, 0, 0});
    return true;
}
bool RoomPolicy::approve(const std::string& actor, const std::string& id, int64_t now) {
    if (!moderatorOrOwner(actor)) return false;
    auto* target = findMutable(id);
    if (!target || (target->state != RoomMemberState::PendingApproval && target->state != RoomMemberState::Invited))
        return false;
    target->state = RoomMemberState::Active;
    target->joined_at = now;
    return true;
}
bool RoomPolicy::promoteModerator(const std::string& actor, const std::string& id) {
    if (actor != owner_id_) return false;
    auto* target = findMutable(id);
    if (!target || target->state != RoomMemberState::Active || target->role != RoomRole::Member) return false;
    target->role = RoomRole::Moderator;
    return true;
}
bool RoomPolicy::demoteModerator(const std::string& actor, const std::string& id) {
    if (actor != owner_id_) return false;
    auto* target = findMutable(id);
    if (!target || target->role != RoomRole::Moderator) return false;
    target->role = RoomRole::Member;
    return true;
}
bool RoomPolicy::mute(const std::string& actor, const std::string& id, int64_t until) {
    if (!outranks(actor, id) || until <= 0) return false;
    auto* target = findMutable(id);
    target->state = RoomMemberState::Muted;
    target->muted_until = until;
    return true;
}
bool RoomPolicy::unmute(const std::string& actor, const std::string& id) {
    if (!outranks(actor, id)) return false;
    auto* target = findMutable(id);
    if (target->state != RoomMemberState::Muted) return false;
    target->state = RoomMemberState::Active;
    target->muted_until = 0;
    return true;
}
bool RoomPolicy::kick(const std::string& actor, const std::string& id) {
    if (!outranks(actor, id)) return false;
    members_.erase(std::remove_if(members_.begin(), members_.end(), [&](const RoomMember& m) { return m.peer_id == id; }), members_.end());
    return true;
}
bool RoomPolicy::ban(const std::string& actor, const std::string& id) {
    if (!outranks(actor, id)) return false;
    if (std::find(banned_ids_.begin(), banned_ids_.end(), id) == banned_ids_.end()) banned_ids_.push_back(id);
    auto* target = findMutable(id);
    if (target) target->state = RoomMemberState::Banned;
    return true;
}
bool RoomPolicy::unban(const std::string& actor, const std::string& id) {
    if (actor != owner_id_) return false;
    const auto old = banned_ids_.size();
    banned_ids_.erase(std::remove(banned_ids_.begin(), banned_ids_.end(), id), banned_ids_.end());
    if (old == banned_ids_.size()) return false;
    members_.erase(std::remove_if(members_.begin(), members_.end(), [&](const RoomMember& m) { return m.peer_id == id; }), members_.end());
    return true;
}
bool RoomPolicy::canPost(const std::string& id, int64_t now) const {
    const auto* m = find(id);
    if (!m || m->state == RoomMemberState::PendingApproval || m->state == RoomMemberState::Invited ||
        m->state == RoomMemberState::Banned) return false;
    return m->state != RoomMemberState::Muted || m->muted_until <= now;
}
Json RoomPolicy::toJson() const {
    Json root = Json::object();
    root.set("version", 1);
    root.set("roomId", room_id_);
    root.set("ownerId", owner_id_);
    root.set("maxMembers", max_members_);
    Json members = Json::array();
    for (const auto& m : members_) {
        Json item = Json::object();
        item.set("peerId", m.peer_id);
        item.set("role", roomRoleName(m.role));
        item.set("state", roomMemberStateName(m.state));
        item.set("joinedAt", m.joined_at);
        item.set("mutedUntil", m.muted_until);
        members.push(item);
    }
    root.set("members", members);
    Json banned = Json::array();
    for (const auto& id : banned_ids_) banned.push(id);
    root.set("banned", banned);
    return root;
}
RoomPolicy RoomPolicy::fromJson(const Json& value, std::string* error) {
    RoomPolicy p;
    auto fail = [&](const char* message) { if (error) *error = message; return RoomPolicy{}; };
    if (!value.isObject() || value.getInt("version", 0) != 1) return fail("invalid room policy version");
    p.room_id_ = value.getString("roomId");
    p.owner_id_ = value.getString("ownerId");
    p.max_members_ = static_cast<uint32_t>(value.getInt("maxMembers", 0));
    if (!validId(p.room_id_) || !validId(p.owner_id_) || p.max_members_ < 2 || p.max_members_ > 256 ||
        !value["members"].isArray() || value["members"].size() > p.max_members_ ||
        !value["banned"].isArray() || value["banned"].size() > 4096) return fail("invalid room policy fields");
    bool ownerFound = false;
    for (const auto& item : value["members"].elements()) {
        RoomMember m;
        m.peer_id = item.getString("peerId");
        m.role = parseRole(item.getString("role"));
        m.state = parseState(item.getString("state"));
        m.joined_at = item.getInt("joinedAt");
        m.muted_until = item.getInt("mutedUntil");
        if (!validId(m.peer_id) || p.find(m.peer_id)) return fail("invalid or duplicate room member");
        if (m.peer_id == p.owner_id_ && m.role == RoomRole::Owner && m.state == RoomMemberState::Active) ownerFound = true;
        if (m.peer_id != p.owner_id_ && m.role == RoomRole::Owner) return fail("multiple room owners");
        p.members_.push_back(m);
    }
    for (const auto& item : value["banned"].elements()) {
        const std::string id = item.asString();
        if (!validId(id) || std::find(p.banned_ids_.begin(), p.banned_ids_.end(), id) != p.banned_ids_.end())
            return fail("invalid banned member list");
        p.banned_ids_.push_back(id);
    }
    if (!ownerFound) return fail("room owner missing");
    if (error) error->clear();
    return p;
}

} // namespace vc
