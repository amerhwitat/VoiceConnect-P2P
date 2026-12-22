#include "discovery.h"
#include "net.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace vc {
namespace {
constexpr size_t kMaxDirectoryBytes = 1024 * 1024;
constexpr size_t kMaxRooms = 4096;
constexpr size_t kMaxPeers = 8192;
constexpr size_t kMaxObservations = 128;

bool validId(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    for (unsigned char c : value) {
        if (!(std::isalnum(c) || c == '-' || c == '_' || c == '.')) return false;
    }
    return true;
}

bool httpsUrl(const std::string& url) {
    if (url.size() < 9 || url.compare(0, 8, "https://") != 0) return false;
    if (url.find_first_of("\r\n\t ") != std::string::npos) return false;
    const auto authority = url.substr(8, url.find('/', 8) == std::string::npos
        ? std::string::npos : url.find('/', 8) - 8);
    return !authority.empty() && authority.find('@') == std::string::npos;
}


bool validUtf8(const std::string& value) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(value.data());
    size_t i = 0;
    while (i < value.size()) {
        const unsigned char lead = bytes[i++];
        if (lead <= 0x7f) continue;
        uint32_t codepoint = 0;
        size_t continuation_count = 0;
        if (lead >= 0xc2 && lead <= 0xdf) { codepoint = lead & 0x1f; continuation_count = 1; }
        else if (lead >= 0xe0 && lead <= 0xef) { codepoint = lead & 0x0f; continuation_count = 2; }
        else if (lead >= 0xf0 && lead <= 0xf4) { codepoint = lead & 0x07; continuation_count = 3; }
        else return false;
        if (i + continuation_count > value.size()) return false;
        for (size_t n = 0; n < continuation_count; ++n) {
            const unsigned char next = bytes[i++];
            if ((next & 0xc0) != 0x80) return false;
            if (n == 0 && lead == 0xe0 && next < 0xa0) return false;
            if (n == 0 && lead == 0xed && next >= 0xa0) return false;
            if (n == 0 && lead == 0xf0 && next < 0x90) return false;
            if (n == 0 && lead == 0xf4 && next > 0x8f) return false;
            codepoint = (codepoint << 6) | (next & 0x3f);
        }
        if (codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) return false;
    }
    return true;
}

bool validPort(const std::string& value) {
    if (value.empty()) return false;
    uint32_t port = 0;
    for (unsigned char ch : value) {
        if (ch < '0' || ch > '9') return false;
        const uint32_t digit = static_cast<uint32_t>(ch - '0');
        if (port > 6553u || (port == 6553u && digit > 5u)) return false;
        port = port * 10u + digit;
    }
    return port != 0;
}

bool validPeerEndpoint(const std::string& endpoint) {
    if (endpoint.empty() || endpoint.size() > 256 || !validUtf8(endpoint)) return false;
    for (unsigned char ch : endpoint) if (ch <= 0x20 || ch == 0x7f) return false;
    if (isIpv4Literal(endpoint) || isIpv6Literal(endpoint)) return true;

    if (endpoint.front() == '[') {
        const size_t close = endpoint.find(']');
        if (close == std::string::npos || close <= 1 || close + 1 >= endpoint.size() ||
            endpoint[close + 1] != ':') return false;
        return isIpv6Literal(endpoint.substr(1, close - 1)) &&
               validPort(endpoint.substr(close + 2));
    }

    const size_t colon = endpoint.find_last_of(':');
    if (colon == std::string::npos || colon == 0 ||
        endpoint.find(':') != colon) return false;
    return isIpv4Literal(endpoint.substr(0, colon)) &&
           validPort(endpoint.substr(colon + 1));
}

int64_t positiveInt(const Json& j, const char* key) {
    const int64_t v = j.getInt(key, 0);
    return v > 0 ? v : 0;
}
} // namespace

bool isValidDiscoveryUtf8(const std::string& value) { return validUtf8(value); }
bool isValidPeerEndpoint(const std::string& endpoint) { return validPeerEndpoint(endpoint); }

const char* discoveryTrustName(DiscoveryTrust trust) {
    switch (trust) {
        case DiscoveryTrust::Unknown: return "unknown";
        case DiscoveryTrust::Pending: return "pending";
        case DiscoveryTrust::Approved: return "approved";
        case DiscoveryTrust::Blocked: return "blocked";
    }
    return "unknown";
}

DiscoveryTrust parseDiscoveryTrust(const std::string& value) {
    if (value == "pending") return DiscoveryTrust::Pending;
    if (value == "approved") return DiscoveryTrust::Approved;
    if (value == "blocked") return DiscoveryTrust::Blocked;
    return DiscoveryTrust::Unknown;
}

Json DiscoveredPeer::toJson() const {
    Json j = Json::object();
    j.set("peerId", peer_id);
    j.set("displayName", display_name);
    j.set("endpoint", endpoint);
    if (has_location) { j.set("latitude", latitude); j.set("longitude", longitude); }
    j.set("source", source);
    j.set("publicKeyFingerprint", public_key_fingerprint);
    j.set("trustState", discoveryTrustName(trust));
    j.set("lastSeenAt", last_seen_at);
    j.set("expiresAt", expires_at);
    return j;
}

DiscoveredPeer DiscoveredPeer::fromJson(const Json& j) {
    DiscoveredPeer p;
    p.peer_id = j.getString("peerId");
    p.display_name = j.getString("displayName");
    p.endpoint = j.getString("endpoint");
    if (j.has("latitude") && j.has("longitude")) {
        const double lat = j.getDouble("latitude", 999.0);
        const double lon = j.getDouble("longitude", 999.0);
        if (std::isfinite(lat) && std::isfinite(lon) && lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0) {
            p.latitude = lat; p.longitude = lon; p.has_location = true;
        }
    }
    p.source = j.getString("source", "authenticated-rendezvous");
    p.public_key_fingerprint = j.getString("publicKeyFingerprint");
    p.trust = parseDiscoveryTrust(j.getString("trustState", "pending"));
    p.last_seen_at = positiveInt(j, "lastSeenAt");
    p.expires_at = positiveInt(j, "expiresAt");
    return p;
}

Json DiscoveredRoom::toJson() const {
    Json j = Json::object();
    j.set("roomId", room_id);
    j.set("source", "authenticated-rendezvous");
    j.set("peerCount", peer_count);
    j.set("updatedAt", updated_at);
    j.set("lastSeenAt", last_seen_at);
    j.set("expiresAt", expires_at);
    return j;
}

DiscoveredRoom DiscoveredRoom::fromJson(const Json& j) {
    DiscoveredRoom r;
    r.room_id = j.getString("roomId");
    r.peer_count = static_cast<uint32_t>(std::max<int64_t>(0, std::min<int64_t>(64, j.getInt("peerCount", 0))));
    r.updated_at = positiveInt(j, "updatedAt");
    r.last_seen_at = positiveInt(j, "lastSeenAt");
    r.expires_at = positiveInt(j, "expiresAt");
    return r;
}

Json NetworkObservation::toJson() const {
    Json j = Json::object();
    j.set("method", method);
    j.set("address", address);
    j.set("addressFamily", address_family);
    j.set("observedAt", observed_at);
    j.set("expiresAt", expires_at);
    j.set("userOptIn", user_opt_in);
    return j;
}

NetworkObservation NetworkObservation::fromJson(const Json& j) {
    NetworkObservation n;
    n.method = j.getString("method");
    n.address = j.getString("address");
    n.address_family = j.getString("addressFamily");
    n.observed_at = positiveInt(j, "observedAt");
    n.expires_at = positiveInt(j, "expiresAt");
    n.user_opt_in = j.getBool("userOptIn", false);
    return n;
}

Json DiscoveryModelFeatures::toJson() const {
    Json j = Json::object();
    j.set("sampleCount", sample_count);
    j.set("directSuccess", direct_success);
    j.set("relaySuccess", relay_success);
    j.set("discoveryLatencyBucket", discovery_latency_bucket);
    return j;
}

DiscoveryModelFeatures DiscoveryModelFeatures::fromJson(const Json& j) {
    DiscoveryModelFeatures f;
    f.sample_count = static_cast<uint32_t>(std::max<int64_t>(0, j.getInt("sampleCount", 0)));
    f.direct_success = static_cast<uint32_t>(std::max<int64_t>(0, j.getInt("directSuccess", 0)));
    f.relay_success = static_cast<uint32_t>(std::max<int64_t>(0, j.getInt("relaySuccess", 0)));
    const std::string bucket = j.getString("discoveryLatencyBucket", "unknown");
    if (bucket == "under-100ms" || bucket == "100-500ms" ||
        bucket == "500-2000ms" || bucket == "over-2000ms" || bucket == "unknown") {
        f.discovery_latency_bucket = bucket;
    }
    return f;
}

Json DiscoveryCache::toJson() const {
    Json root = Json::object();
    root.set("schemaVersion", 1);
    root.set("updatedAt", updated_at);
    Json peer_list = Json::array();
    for (const auto& peer : peers) peer_list.push(peer.toJson());
    root.set("peers", peer_list);
    Json room_list = Json::array();
    for (const auto& room : rooms) room_list.push(room.toJson());
    root.set("rooms", room_list);
    Json observations = Json::array();
    for (const auto& item : network_observations) {
        if (item.user_opt_in) observations.push(item.toJson());
    }
    root.set("networkObservations", observations);
    Json revoked = Json::array();
    for (const auto& peerId : revoked_peer_ids) revoked.push(peerId);
    root.set("revokedPeerIds", revoked);
    root.set("modelFeatures", model_features.toJson());
    return root;
}

DiscoveryCache DiscoveryCache::fromJson(const Json& value, std::string* error) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return DiscoveryCache{};
    };
    if (!value.isObject() || value.getInt("schemaVersion", 0) != 1)
        return fail("unsupported discovery cache schema");
    DiscoveryCache cache;
    cache.updated_at = positiveInt(value, "updatedAt");
    if (value.has("peers")) {
        const auto& list = value["peers"];
        if (!list.isArray() || list.size() > kMaxPeers) return fail("invalid peer cache");
        for (const auto& item : list.elements()) {
            auto peer = DiscoveredPeer::fromJson(item);
            if (!validId(peer.peer_id) || !validUtf8(peer.display_name) ||
                (!peer.endpoint.empty() && !validPeerEndpoint(peer.endpoint)) || peer.expires_at <= 0 ||
                (peer.source != "lan" && peer.source != "configured-peer" &&
                 peer.source != "authenticated-rendezvous" && peer.source != "user-import"))
                return fail("invalid peer cache record");
            cache.peers.push_back(std::move(peer));
        }
    }
    if (value.has("rooms")) {
        const auto& list = value["rooms"];
        if (!list.isArray() || list.size() > kMaxRooms) return fail("invalid room cache");
        for (const auto& item : list.elements()) {
            auto room = DiscoveredRoom::fromJson(item);
            if (!validId(room.room_id) || room.expires_at <= 0)
                return fail("invalid room cache record");
            cache.rooms.push_back(std::move(room));
        }
    }
    if (value.has("networkObservations")) {
        const auto& list = value["networkObservations"];
        if (!list.isArray() || list.size() > kMaxObservations) return fail("invalid network observations");
        for (const auto& item : list.elements()) {
            auto observation = NetworkObservation::fromJson(item);
            if (!observation.user_opt_in) continue;
            if ((observation.method != "stun" && observation.method != "configured-diagnostic-endpoint") ||
                (observation.address_family != "ipv4" && observation.address_family != "ipv6") ||
                observation.expires_at <= 0)
                return fail("invalid network observation");
            cache.network_observations.push_back(std::move(observation));
        }
    }
    if (value.has("revokedPeerIds")) {
        const auto& list = value["revokedPeerIds"];
        if (!list.isArray() || list.size() > kMaxPeers) return fail("invalid revocation tombstones");
        for (const auto& item : list.elements()) {
            const std::string peerId = item.asString();
            if (!validId(peerId)) return fail("invalid revoked peer ID");
            if (std::find(cache.revoked_peer_ids.begin(), cache.revoked_peer_ids.end(), peerId) == cache.revoked_peer_ids.end())
                cache.revoked_peer_ids.push_back(peerId);
        }
    }
    for (auto& peer : cache.peers) {
        if (std::find(cache.revoked_peer_ids.begin(), cache.revoked_peer_ids.end(), peer.peer_id) != cache.revoked_peer_ids.end())
            peer.trust = DiscoveryTrust::Blocked;
    }
    if (value.has("modelFeatures"))
        cache.model_features = DiscoveryModelFeatures::fromJson(value["modelFeatures"]);
    if (error) error->clear();
    return cache;
}


bool DiscoveryCache::observePeer(const DiscoveredPeer& incoming) {
    if (!validId(incoming.peer_id) || !validUtf8(incoming.display_name) ||
        (!incoming.endpoint.empty() && !validPeerEndpoint(incoming.endpoint)) ||
        incoming.expires_at <= incoming.last_seen_at || incoming.last_seen_at <= 0 ||
        incoming.expires_at <= 0 || incoming.display_name.size() > 128) return false;
    const bool revoked = std::find(revoked_peer_ids.begin(), revoked_peer_ids.end(), incoming.peer_id) != revoked_peer_ids.end();
    auto it = std::find_if(peers.begin(), peers.end(), [&](const DiscoveredPeer& p) {
        return p.peer_id == incoming.peer_id;
    });
    DiscoveredPeer next = incoming;
    if (revoked) {
        next.trust = DiscoveryTrust::Blocked;
    } else if (it != peers.end()) {
        // Approval is bound to the observed key fingerprint. A key change resets
        // trust to Pending rather than silently inheriting approval.
        next.trust = (!it->public_key_fingerprint.empty() &&
                      it->public_key_fingerprint == incoming.public_key_fingerprint &&
                      it->trust == DiscoveryTrust::Approved)
                         ? DiscoveryTrust::Approved : DiscoveryTrust::Pending;
    } else {
        next.trust = DiscoveryTrust::Pending;
    }
    if (it == peers.end()) {
        if (peers.size() >= kMaxPeers) return false;
        peers.push_back(std::move(next));
    }
    else *it = std::move(next);
    return true;
}

bool DiscoveryCache::approvePeer(const std::string& peerId, const std::string& verifiedFingerprint) {
    if (verifiedFingerprint.size() != 64 ||
        !std::all_of(verifiedFingerprint.begin(), verifiedFingerprint.end(), [](unsigned char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }) ||
        std::find(revoked_peer_ids.begin(), revoked_peer_ids.end(), peerId) != revoked_peer_ids.end()) return false;
    auto it = std::find_if(peers.begin(), peers.end(), [&](const DiscoveredPeer& p) {
        return p.peer_id == peerId;
    });
    if (it == peers.end() || it->trust != DiscoveryTrust::Pending ||
        it->public_key_fingerprint != verifiedFingerprint) return false;
    it->trust = DiscoveryTrust::Approved;
    return true;
}

bool DiscoveryCache::revokePeer(const std::string& peerId) {
    if (!validId(peerId)) return false;
    if (std::find(revoked_peer_ids.begin(), revoked_peer_ids.end(), peerId) == revoked_peer_ids.end())
        revoked_peer_ids.push_back(peerId);
    auto it = std::find_if(peers.begin(), peers.end(), [&](const DiscoveredPeer& p) {
        return p.peer_id == peerId;
    });
    if (it != peers.end()) it->trust = DiscoveryTrust::Blocked;
    return true;
}

bool DiscoveryCache::blockPeer(const std::string& peerId) {
    if (!validId(peerId)) return false;
    auto it = std::find_if(peers.begin(), peers.end(), [&](const DiscoveredPeer& p) {
        return p.peer_id == peerId;
    });
    if (it == peers.end()) return false;
    it->trust = DiscoveryTrust::Blocked;
    return true;
}

void DiscoveryCache::pruneExpired(int64_t now) {
    peers.erase(std::remove_if(peers.begin(), peers.end(),
        [&](const DiscoveredPeer& p) { return p.expires_at <= now; }), peers.end());
    rooms.erase(std::remove_if(rooms.begin(), rooms.end(),
        [&](const DiscoveredRoom& r) { return r.expires_at <= now; }), rooms.end());
    network_observations.erase(std::remove_if(network_observations.begin(), network_observations.end(),
        [&](const NetworkObservation& n) { return !n.user_opt_in || n.expires_at <= now; }),
        network_observations.end());
    updated_at = now;
}

RoomDirectoryClient::RoomDirectoryClient(DiscoveryHttpsRequest transport)
    : transport_(std::move(transport)) {}

bool RoomDirectoryClient::fetch(const std::string& url, const std::string& token,
                                std::vector<DiscoveredRoom>& rooms, std::string* error) const {
    if (!httpsUrl(url)) {
        if (error) *error = "room directory URL must use HTTPS without embedded credentials";
        return false;
    }
    if (token.size() < 32 || token.size() > 4096 || token.find_first_of("\r\n") != std::string::npos) {
        if (error) *error = "invalid bearer token";
        return false;
    }
    if (!transport_) {
        if (error) *error = "no platform HTTPS transport configured";
        return false;
    }
    std::string body;
    if (!transport_("GET", url, token, "", body, error)) return false;
    if (body.size() > kMaxDirectoryBytes) {
        if (error) *error = "room directory response exceeds size limit";
        return false;
    }
    return parseDirectory(body, rooms, error);
}


bool RoomDirectoryClient::publishRoom(const std::string& url, const std::string& token,
                                      const std::string& roomId, const std::string& clientId,
                                      bool discoverable, int64_t* expiresAt,
                                      std::string* error) const {
    if (!httpsUrl(url)) {
        if (error) *error = "room registration URL must use HTTPS without embedded credentials";
        return false;
    }
    if (token.size() < 32 || token.size() > 4096 || token.find_first_of("\\r\\n") != std::string::npos) {
        if (error) *error = "invalid bearer token";
        return false;
    }
    if (!validId(roomId) || !validId(clientId)) {
        if (error) *error = "invalid room or client ID";
        return false;
    }
    if (!transport_) {
        if (error) *error = "no platform HTTPS transport configured";
        return false;
    }
    Json request = Json::object();
    request.set("room", roomId);
    request.set("clientId", clientId);
    request.set("discoverable", discoverable);
    std::string body;
    if (!transport_("POST", url, token, request.dump(), body, error)) return false;
    if (body.size() > 65536) {
        if (error) *error = "room registration response exceeds size limit";
        return false;
    }
    std::string parseError;
    Json result = Json::parse(body, &parseError);
    const int64_t expiry = result.getInt("expiresAt", 0);
    if (!parseError.empty() || !result.isObject() || !result.getBool("ok", false) ||
        result.getString("room") != roomId || (discoverable && expiry <= 0)) {
        if (error) *error = "invalid room registration response";
        return false;
    }
    if (expiresAt) *expiresAt = expiry;
    if (error) error->clear();
    return true;
}

bool RoomDirectoryClient::parseDirectory(const std::string& body,
                                         std::vector<DiscoveredRoom>& rooms,
                                         std::string* error) {
    if (body.size() > kMaxDirectoryBytes) {
        if (error) *error = "room directory response exceeds size limit";
        return false;
    }
    std::string parse_error;
    Json root = Json::parse(body, &parse_error);
    if (!parse_error.empty() || !root.isObject() || root.getInt("version", 0) != 1 ||
        !root.has("rooms") || !root["rooms"].isArray() || root["rooms"].size() > kMaxRooms) {
        if (error) *error = "invalid room directory response";
        return false;
    }
    std::vector<DiscoveredRoom> parsed;
    for (const auto& item : root["rooms"].elements()) {
        DiscoveredRoom room;
        room.room_id = item.getString("room");
        room.peer_count = static_cast<uint32_t>(std::max<int64_t>(0, std::min<int64_t>(64, item.getInt("peerCount", 0))));
        room.updated_at = positiveInt(item, "updatedAt");
        if (!validId(room.room_id) || room.updated_at <= 0) {
            if (error) *error = "invalid room entry";
            return false;
        }
        room.last_seen_at = room.updated_at;
        room.expires_at = room.updated_at + 300000;
        parsed.push_back(std::move(room));
    }
    rooms.swap(parsed);
    if (error) error->clear();
    return true;
}


bool RoomDirectoryClient::parsePeerDirectory(const std::string& body,
                                             std::vector<DiscoveredPeer>& peers,
                                             std::string* error) {
    if (body.size() > kMaxDirectoryBytes) {
        if (error) *error = "peer directory response exceeds size limit";
        return false;
    }
    std::string parseError;
    Json root = Json::parse(body, &parseError);
    if (!parseError.empty() || !root.isObject() || root.getInt("version", 0) != 1 ||
        !root.has("peers") || !root["peers"].isArray() || root["peers"].size() > kMaxPeers) {
        if (error) *error = "invalid peer directory response";
        return false;
    }
    std::vector<DiscoveredPeer> parsed;
    for (const auto& item : root["peers"].elements()) {
        DiscoveredPeer peer;
        peer.peer_id = item.getString("peerId");
        peer.display_name = item.getString("displayName");
        peer.endpoint = item.getString("endpoint");
        if (item.has("latitude") && item.has("longitude")) {
            const double lat = item.getDouble("latitude", 999.0);
            const double lon = item.getDouble("longitude", 999.0);
            if (!std::isfinite(lat) || !std::isfinite(lon) || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
                if (error) *error = "invalid peer location coordinates";
                return false;
            }
            peer.latitude = lat; peer.longitude = lon; peer.has_location = true;
        }
        if (!peer.endpoint.empty() && !validPeerEndpoint(peer.endpoint)) {
            if (error) *error = "invalid peer endpoint address";
            return false;
        }
        peer.source = "authenticated-rendezvous";
        peer.trust = DiscoveryTrust::Pending;
        peer.last_seen_at = positiveInt(item, "lastSeenAt");
        peer.expires_at = positiveInt(item, "expiresAt");
        if (!validId(peer.peer_id) || !validUtf8(peer.display_name) ||
            (!peer.endpoint.empty() && !validPeerEndpoint(peer.endpoint)) ||
            peer.display_name.size() > 128 || peer.last_seen_at <= 0 ||
            peer.expires_at <= peer.last_seen_at) {
            if (error) *error = "invalid peer directory entry";
            return false;
        }
        parsed.push_back(std::move(peer));
    }
    peers.swap(parsed);
    if (error) error->clear();
    return true;
}

} // namespace vc
