// VoiceConnect P2P - privacy-bounded room directory and discovery cache.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "json.h"

namespace vc {

enum class DiscoveryTrust { Unknown, Pending, Approved, Blocked };

struct DiscoveredPeer {
    std::string peer_id;
    std::string display_name;
    std::string endpoint;
    // Approximate coordinates are shared explicitly by the peer; never inferred from raw IP locally.
    double latitude = 0.0;
    double longitude = 0.0;
    bool has_location = false;
    std::string source = "authenticated-rendezvous";
    std::string public_key_fingerprint;
    DiscoveryTrust trust = DiscoveryTrust::Pending;
    int64_t last_seen_at = 0;
    int64_t expires_at = 0;

    Json toJson() const;
    static DiscoveredPeer fromJson(const Json& value);
};

struct DiscoveredRoom {
    std::string room_id;
    uint32_t peer_count = 0;
    int64_t updated_at = 0;
    int64_t last_seen_at = 0;
    int64_t expires_at = 0;

    Json toJson() const;
    static DiscoveredRoom fromJson(const Json& value);
};

struct NetworkObservation {
    std::string method;
    std::string address;
    std::string address_family;
    int64_t observed_at = 0;
    int64_t expires_at = 0;
    bool user_opt_in = false;

    Json toJson() const;
    static NetworkObservation fromJson(const Json& value);
};

struct DiscoveryModelFeatures {
    uint32_t sample_count = 0;
    uint32_t direct_success = 0;
    uint32_t relay_success = 0;
    std::string discovery_latency_bucket = "unknown";

    Json toJson() const;
    static DiscoveryModelFeatures fromJson(const Json& value);
};

struct DiscoveryCache {
    uint32_t schema_version = 1;
    int64_t updated_at = 0;
    std::vector<DiscoveredPeer> peers;
    std::vector<DiscoveredRoom> rooms;
    std::vector<NetworkObservation> network_observations;
    // Revocation tombstones are durable and are never cleared by a fresh observation.
    std::vector<std::string> revoked_peer_ids;
    DiscoveryModelFeatures model_features;

    bool observePeer(const DiscoveredPeer& peer);
    bool approvePeer(const std::string& peer_id, const std::string& verified_fingerprint);
    bool revokePeer(const std::string& peer_id);
    bool blockPeer(const std::string& peer_id);

    Json toJson() const;
    static DiscoveryCache fromJson(const Json& value, std::string* error = nullptr);
    void pruneExpired(int64_t now);
};

// The transport must enforce certificate/hostname validation, HTTPS-only
// redirects, bounded response size and a short timeout. Bearer tokens are
// supplied at call time and are never persisted by this module.
using DiscoveryHttpsRequest = std::function<bool(
    const std::string& method, const std::string& url, const std::string& bearer_token,
    const std::string& request_body, std::string& response_body, std::string* error)>;

class RoomDirectoryClient {
public:
    explicit RoomDirectoryClient(DiscoveryHttpsRequest transport);
    bool fetch(const std::string& https_url, const std::string& bearer_token,
               std::vector<DiscoveredRoom>& rooms, std::string* error = nullptr) const;

    bool publishRoom(const std::string& https_url, const std::string& bearer_token,
                     const std::string& room_id, const std::string& client_id,
                     bool discoverable, int64_t* expires_at = nullptr,
                     std::string* error = nullptr) const;

    static bool parseDirectory(const std::string& body,
                               std::vector<DiscoveredRoom>& rooms,
                               std::string* error = nullptr);
    static bool parsePeerDirectory(const std::string& body,
                                   std::vector<DiscoveredPeer>& peers,
                                   std::string* error = nullptr);

private:
    DiscoveryHttpsRequest transport_;
};

// Strict UTF-8 and numeric IP endpoint validation shared by discovery ingress
// and tests. Endpoints may be an IP literal or IP:port / [IPv6]:port.
bool isValidDiscoveryUtf8(const std::string& value);
bool isValidPeerEndpoint(const std::string& endpoint);

const char* discoveryTrustName(DiscoveryTrust trust);
DiscoveryTrust parseDiscoveryTrust(const std::string& value);

} // namespace vc
