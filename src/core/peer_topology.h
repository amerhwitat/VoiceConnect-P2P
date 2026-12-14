// Bounded peer-discovery topology and explicit trust lifecycle.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace vc {

enum class DiscoveryTransport { KnownAddress, LanUdp, Mdns, HttpsDirectory };
enum class PeerTrust { Unverified, PendingApproval, Approved, Revoked };

struct DiscoveryObservation {
    std::string peer_id;
    std::string display_name;
    std::string endpoint;
    std::string room_id;
    std::string room_name;
    DiscoveryTransport transport = DiscoveryTransport::KnownAddress;
    uint64_t observed_at = 0;
};

struct TopologyPeer {
    std::string peer_id;
    std::string display_name;
    std::set<std::string> endpoints;
    std::set<std::string> rooms;
    PeerTrust trust = PeerTrust::Unverified;
    uint64_t last_seen = 0;
};

struct TopologyRoom {
    std::string room_id;
    std::string name;
    std::set<std::string> peers;
    uint64_t last_seen = 0;
};

struct TopologySnapshot {
    std::vector<TopologyPeer> peers;
    std::vector<TopologyRoom> rooms;
    size_t pending_approvals = 0;
};

bool isValidUtf8(const std::string& value);
bool isSupportedDiscoveryEndpoint(const std::string& endpoint);

class PeerTopology {
public:
    bool observe(const DiscoveryObservation& observation, std::string* error = nullptr);
    bool approve(const std::string& peer_id);
    bool revoke(const std::string& peer_id);
    TopologySnapshot snapshot() const;
    void expire(uint64_t now, uint64_t max_age_seconds);
    void clear();

private:
    static constexpr size_t kMaxPeers = 4096;
    static constexpr size_t kMaxRooms = 4096;
    static constexpr size_t kMaxEndpointsPerPeer = 16;
    static constexpr size_t kMaxRoomsPerPeer = 64;
    static constexpr size_t kMaxPeersPerRoom = 64;
    std::map<std::string, TopologyPeer> peers_;
    std::map<std::string, TopologyRoom> rooms_;
};

}  // namespace vc
