#include "peer_topology.h"

#include <algorithm>
#include <cctype>

namespace vc {
namespace {

bool validUtf8(const unsigned char* p, size_t n) {
    size_t i = 0;
    while (i < n) {
        const unsigned char c = p[i++];
        if (c <= 0x7f) continue;
        uint32_t cp = 0;
        size_t extra = 0;
        if (c >= 0xc2 && c <= 0xdf) { cp = c & 0x1f; extra = 1; }
        else if (c >= 0xe0 && c <= 0xef) { cp = c & 0x0f; extra = 2; }
        else if (c >= 0xf0 && c <= 0xf4) { cp = c & 0x07; extra = 3; }
        else return false;
        if (i + extra > n) return false;
        for (size_t j = 0; j < extra; ++j) {
            const unsigned char d = p[i++];
            if ((d & 0xc0) != 0x80) return false;
            cp = (cp << 6) | (d & 0x3f);
        }
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
            (extra == 3 && cp < 0x10000) || cp > 0x10ffff ||
            (cp >= 0xd800 && cp <= 0xdfff)) return false;
    }
    return true;
}

bool validPort(const std::string& value) {
    if (value.empty()) return false;
    unsigned long port = 0;
    for (unsigned char c : value) {
        if (!std::isdigit(c)) return false;
        port = port * 10 + static_cast<unsigned long>(c - '0');
        if (port > 65535) return false;
    }
    return port >= 1;
}

bool validHostPort(const std::string& value) {
    if (value.empty() || value.size() > 300) return false;
    if (value.front() == '[') {
        const auto end = value.find(']');
        if (end == std::string::npos || end == 1 || end + 1 >= value.size() || value[end + 1] != ':') return false;
        return validPort(value.substr(end + 2));
    }
    const auto colon = value.find_last_of(':');
    if (colon == std::string::npos || colon == 0) return false;
    return validPort(value.substr(colon + 1));
}

bool localHttpEndpoint(const std::string& endpoint) {
    if (endpoint.rfind("http://", 0) != 0) return false;
    const size_t start = 7;
    const size_t end = endpoint.find_first_of("/?#", start);
    std::string authority = endpoint.substr(start,
        end == std::string::npos ? std::string::npos : end - start);
    if (authority.empty() || authority.find('@') != std::string::npos) return false;

    std::string host;
    if (authority.front() == '[') {
        const size_t close = authority.find(']');
        if (close == std::string::npos) return false;
        host = authority.substr(0, close + 1);
        const std::string port = authority.substr(close + 1);
        if (!port.empty() && (port.front() != ':' || !validPort(port.substr(1)))) return false;
    } else {
        const size_t colon = authority.find_last_of(':');
        if (colon != std::string::npos) {
            host = authority.substr(0, colon);
            if (!validPort(authority.substr(colon + 1))) return false;
        } else host = authority;
    }
    std::transform(host.begin(), host.end(), host.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (host == "localhost" || host == "127.0.0.1" || host == "[::1]") return true;

    // Accept only syntactically valid RFC1918 IPv4 literals; prefix matches
    // such as "10.attacker.example" must not be treated as local addresses.
    unsigned octets[4] = {0, 0, 0, 0};
    size_t pos = 0;
    for (size_t i = 0; i < 4; ++i) {
        const size_t dot = host.find('.', pos);
        const size_t stop = (i == 3) ? std::string::npos : dot;
        if (i != 3 && dot == std::string::npos) return false;
        const std::string part = host.substr(pos, stop == std::string::npos ? stop : stop - pos);
        if (part.empty() || part.size() > 3 ||
            !std::all_of(part.begin(), part.end(), [](unsigned char c) { return std::isdigit(c); })) return false;
        unsigned value = 0;
        for (unsigned char c : part) value = value * 10 + static_cast<unsigned>(c - '0');
        if (value > 255) return false;
        octets[i] = value;
        pos = (i == 3) ? host.size() : dot + 1;
    }
    if (pos != host.size()) return false;
    return octets[0] == 10 ||
        (octets[0] == 192 && octets[1] == 168) ||
        (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31);
}

}  // namespace

bool isValidUtf8(const std::string& value) {
    return validUtf8(reinterpret_cast<const unsigned char*>(value.data()), value.size());
}

bool isSupportedDiscoveryEndpoint(const std::string& endpoint) {
    if (endpoint.empty() || endpoint.size() > 2048 || !isValidUtf8(endpoint) ||
        endpoint.find_first_of("\r\n\t ") != std::string::npos) return false;
    if (endpoint.rfind("udp://", 0) == 0) return validHostPort(endpoint.substr(6));
    if (endpoint.rfind("https://", 0) == 0) {
        const size_t authorityStart = 8;
        const size_t slash = endpoint.find('/', authorityStart);
        const std::string authority = endpoint.substr(authorityStart,
            slash == std::string::npos ? std::string::npos : slash - authorityStart);
        return !authority.empty() && authority.find('@') == std::string::npos;
    }
    return localHttpEndpoint(endpoint);
}

bool PeerTopology::observe(const DiscoveryObservation& o, std::string* error) {
    const bool transportMatches =
        (o.transport == DiscoveryTransport::HttpsDirectory && o.endpoint.rfind("https://", 0) == 0) ||
        ((o.transport == DiscoveryTransport::LanUdp || o.transport == DiscoveryTransport::Mdns) &&
         o.endpoint.rfind("udp://", 0) == 0) ||
        o.transport == DiscoveryTransport::KnownAddress;
    if (o.peer_id.empty() || o.peer_id.size() > 128 || !isValidUtf8(o.peer_id) ||
        o.display_name.size() > 512 || !isValidUtf8(o.display_name) ||
        o.room_id.size() > 128 || !isValidUtf8(o.room_id) ||
        o.room_name.size() > 512 || !isValidUtf8(o.room_name) ||
        !transportMatches || !isSupportedDiscoveryEndpoint(o.endpoint)) {
        if (error) *error = "invalid identity, UTF-8 metadata, transport or discovery endpoint";
        return false;
    }

    auto found = peers_.find(o.peer_id);
    const bool isNewPeer = found == peers_.end();
    if (isNewPeer && peers_.size() >= kMaxPeers) {
        if (error) *error = "peer topology capacity reached";
        return false;
    }
    if (!isNewPeer && found->second.trust == PeerTrust::Revoked) {
        if (error) *error = "peer identity has been revoked";
        return false;
    }
    if (!isNewPeer && found->second.endpoints.count(o.endpoint) == 0 &&
        found->second.endpoints.size() >= kMaxEndpointsPerPeer) {
        if (error) *error = "peer endpoint capacity reached";
        return false;
    }
    if (!o.room_id.empty()) {
        const auto roomIt = rooms_.find(o.room_id);
        if (roomIt == rooms_.end() && rooms_.size() >= kMaxRooms) {
            if (error) *error = "room topology capacity reached";
            return false;
        }
        if (!isNewPeer && found->second.rooms.count(o.room_id) == 0 &&
            found->second.rooms.size() >= kMaxRoomsPerPeer) {
            if (error) *error = "peer room capacity reached";
            return false;
        }
        if (roomIt != rooms_.end() && roomIt->second.peers.count(o.peer_id) == 0 &&
            roomIt->second.peers.size() >= kMaxPeersPerRoom) {
            if (error) *error = "room participant capacity reached";
            return false;
        }
    }

    auto& peer = peers_[o.peer_id];
    if (isNewPeer) {
        peer.peer_id = o.peer_id;
        peer.trust = PeerTrust::PendingApproval;
    }
    if (!o.display_name.empty()) peer.display_name = o.display_name;
    peer.endpoints.insert(o.endpoint);
    peer.last_seen = std::max(peer.last_seen, o.observed_at);
    if (!o.room_id.empty()) {
        peer.rooms.insert(o.room_id);
        auto& room = rooms_[o.room_id];
        room.room_id = o.room_id;
        if (!o.room_name.empty()) room.name = o.room_name;
        room.peers.insert(o.peer_id);
        room.last_seen = std::max(room.last_seen, o.observed_at);
    }
    if (error) error->clear();
    return true;
}

bool PeerTopology::approve(const std::string& peer_id) {
    auto it = peers_.find(peer_id);
    if (it == peers_.end() || it->second.trust == PeerTrust::Revoked) return false;
    it->second.trust = PeerTrust::Approved;
    return true;
}

bool PeerTopology::revoke(const std::string& peer_id) {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) return false;
    it->second.trust = PeerTrust::Revoked;
    return true;
}

TopologySnapshot PeerTopology::snapshot() const {
    TopologySnapshot out;
    for (const auto& item : peers_) {
        out.peers.push_back(item.second);
        if (item.second.trust == PeerTrust::PendingApproval) ++out.pending_approvals;
    }
    for (const auto& item : rooms_) out.rooms.push_back(item.second);
    return out;
}

void PeerTopology::expire(uint64_t now, uint64_t max_age_seconds) {
    for (auto it = peers_.begin(); it != peers_.end();) {
        const bool stale = now >= it->second.last_seen && now - it->second.last_seen > max_age_seconds;
        if (stale && (it->second.trust == PeerTrust::PendingApproval ||
                      it->second.trust == PeerTrust::Unverified)) it = peers_.erase(it);
        else ++it;
    }
    for (auto it = rooms_.begin(); it != rooms_.end();) {
        for (auto p = it->second.peers.begin(); p != it->second.peers.end();) {
            if (peers_.find(*p) == peers_.end()) p = it->second.peers.erase(p);
            else ++p;
        }
        if (it->second.peers.empty()) it = rooms_.erase(it);
        else ++it;
    }
}

void PeerTopology::clear() {
    peers_.clear();
    rooms_.clear();
}

}  // namespace vc
