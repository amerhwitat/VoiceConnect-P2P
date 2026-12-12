// Bounded peer-discovery topology model. This module stores verified observations;
// it deliberately does not scan arbitrary Internet address ranges or auto-trust peers.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace vc {

enum class DiscoveryTransport { KnownAddress, LanUdp, Mdns, HttpsDirectory };
enum class PeerTrust { Unverified, PendingApproval, Approved, Revoked };

struct DiscoveryObservation {
    std::string peer_id;       // Stable cryptographic identity, not a display name.
    std::string display_name;  // UTF-8; may contain Arabic, emoji and symbols.
    std::string endpoint;      // Explicitly advertised or user-configured endpoint.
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

// Strict UTF-8 validation prevents malformed names/messages from corrupting UI
// layout or media/chat metadata. Valid Unicode includes emoji and RTL scripts.
bool isValidUtf8(const std::string& value);

// Accept only explicit, syntactically valid peer endpoints. HTTPS directory
// URLs and local UDP discovery are allowed; arbitrary port-range scanning is not.
bool isSupportedDiscoveryEndpoint(const std::string& endpoint);

class PeerTopology {
public:
    // A newly observed identity is always pending approval. Repeated observations
    // update metadata but never silently elevate trust or reverse a revocation.
    bool observe(const DiscoveryObservation& observation, std::string* error = nullptr);
    bool approve(const std::string& peer_id);
    bool revoke(const std::string& peer_id);
    TopologySnapshot snapshot() const;
    void expire(uint64_t now, uint64_t max_age_seconds);
    void clear();

private:
    std::map<std::string, TopologyPeer> peers_;
    std::map<std::string, TopologyRoom> rooms_;
};

}  // namespace vc
