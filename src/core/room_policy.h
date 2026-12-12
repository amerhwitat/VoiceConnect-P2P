// VoiceConnect P2P - deterministic group-room membership and moderation policy.
// This is a policy/state model; transport authorization must call these methods
// server-side before delivering room events or media.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "json.h"

namespace vc {

enum class RoomRole { Owner, Moderator, Member };
enum class RoomMemberState { Invited, PendingApproval, Active, Muted, Banned };

struct RoomMember {
    std::string peer_id;
    RoomRole role = RoomRole::Member;
    RoomMemberState state = RoomMemberState::PendingApproval;
    int64_t joined_at = 0;
    int64_t muted_until = 0;
};

class RoomPolicy {
public:
    bool create(const std::string& room_id, const std::string& owner_id, uint32_t max_members);
    bool requestJoin(const std::string& peer_id, int64_t now);
    bool invite(const std::string& actor_id, const std::string& peer_id);
    bool approve(const std::string& actor_id, const std::string& peer_id, int64_t now);
    bool promoteModerator(const std::string& actor_id, const std::string& peer_id);
    bool demoteModerator(const std::string& actor_id, const std::string& peer_id);
    bool mute(const std::string& actor_id, const std::string& peer_id, int64_t until);
    bool unmute(const std::string& actor_id, const std::string& peer_id);
    bool kick(const std::string& actor_id, const std::string& peer_id);
    bool ban(const std::string& actor_id, const std::string& peer_id);
    bool unban(const std::string& actor_id, const std::string& peer_id);

    bool canPost(const std::string& peer_id, int64_t now) const;
    const RoomMember* find(const std::string& peer_id) const;
    const std::string& roomId() const { return room_id_; }
    const std::string& ownerId() const { return owner_id_; }
    Json toJson() const;
    static RoomPolicy fromJson(const Json& value, std::string* error = nullptr);

private:
    bool moderatorOrOwner(const std::string& actor_id) const;
    bool outranks(const std::string& actor_id, const std::string& target_id) const;
    RoomMember* findMutable(const std::string& peer_id);
    std::string room_id_;
    std::string owner_id_;
    uint32_t max_members_ = 0;
    std::vector<RoomMember> members_;
    std::vector<std::string> banned_ids_;
};

const char* roomRoleName(RoomRole role);
const char* roomMemberStateName(RoomMemberState state);

} // namespace vc
