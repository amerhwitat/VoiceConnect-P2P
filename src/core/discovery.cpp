#include "discovery.h"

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

bool validHostPort(const std::string& value) {
    if (value.empty() || value.size() > 300) return false;
    if (value.front() == '[') {
        const auto end = value.find(']');
        if (end == std::string::npos || end == 1 || end + 1 >= value.size() || value[end + 1] != ':') return false;
        for (size_t i = end + 2; i < value.size(); ++i) if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
        return end + 2 < value.size();
    }
    const auto colon = value.find_last_of(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 == value.size()) return false;
    for (size_t i = colon + 1; i < value.size(); ++i) if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
    return true;
}

}  // namespace

bool isValidUtf8(const std::string& value) {
    return validUtf8(reinterpret_cast<const unsigned char*>(value.data()), value.size());
}

bool isSupportedDiscoveryEndpoint(const std::string& endpoint) {
    if (endpoint.empty() || endpoint.size() > 2048 || !isValidUtf8(endpoint)) return false;
    if (endpoint.rfind("udp://", 0) == 0) return validHostPort(endpoint.substr(6));
    if (endpoint.rfind("https://", 0) == 0) {
        const std::string authority = endpoint.substr(8, endpoint.find('/', 8) - 8);
        return !authority.empty() && authority.find('@') == std::string::npos &&
               authority.find(' ') == std::string::npos;
    }
    // HTTP is restricted to loopback/LAN development services; public directory
    // discovery must use TLS.
    if (endpoint.rfind("http://localhost", 0) == 0 ||
        endpoint.rfind("http://127.0.0.1", 0) == 0 ||
        endpoint.rfind("http://192.168.", 0) == 0 ||
        endpoint.rfind("http://10.", 0) == 0 ||
        endpoint.rfind("http://172.16.", 0) == 0) return true;
    return false;
}

bool PeerTopology::observe(const DiscoveryObservation& o, std::string* error) {
    if (o.peer_id.empty() || o.peer_id.size() > 128 || !isValidUtf8(o.peer_id) ||
        o.display_name.size() > 512 || !isValidUtf8(o.display_name) ||
        o.room_id.size() > 128 || !isValidUtf8(o.room_id) ||
        o.room_name.size() > 512 || !isValidUtf8(o.room_name) ||
        !isSupportedDiscoveryEndpoint(o.endpoint)) {
        if (error) *error = "invalid identity, UTF-8 metadata, or discovery endpoint";
        return false;
    }
    auto& peer = peers_[o.peer_id];
    if (peer.peer_id.empty()) {
        peer.peer_id = o.peer_id;
        peer.trust = PeerTrust::PendingApproval;
    }
    if (peer.trust == PeerTrust::Revoked) {
        if (error) *error = "peer identity has been revoked";
        return false;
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
        if (stale && (it->second.trust == PeerTrust::PendingApproval || it->second.trust == PeerTrust::Unverified)) it = peers_.erase(it);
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
