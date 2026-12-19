#include "peer_topology.h"

#include <iostream>
#include <string>

int main() {
    vc::PeerTopology topology;
    vc::DiscoveryObservation o;
    o.peer_id = "peer-α";
    o.display_name = "ليلى 🎧";
    o.endpoint = "https://directory.example.test/v1";
    o.room_id = "room-main";
    o.room_name = "غرفة 🎙";
    o.transport = vc::DiscoveryTransport::HttpsDirectory;
    o.observed_at = 100;

    std::string error;
    if (!topology.observe(o, &error)) return 1;
    auto snapshot = topology.snapshot();
    if (snapshot.peers.size() != 1 || snapshot.pending_approvals != 1) return 2;
    if (snapshot.peers[0].trust != vc::PeerTrust::PendingApproval) return 3;
    if (!topology.approve(o.peer_id)) return 4;
    if (topology.snapshot().peers[0].trust != vc::PeerTrust::Approved) return 5;
    if (!topology.revoke(o.peer_id)) return 6;
    if (topology.observe(o, &error)) return 7;
    if (topology.snapshot().peers.size() != 1) return 8; // revocation tombstone

    vc::DiscoveryObservation malformed = o;
    malformed.peer_id = std::string("\xC0\xAF", 2);
    if (topology.observe(malformed, &error)) return 9;
    if (vc::isValidUtf8(malformed.peer_id)) return 10;
    if (!vc::isValidUtf8("مرحبا 🎧")) return 11;
    if (!vc::isSupportedDiscoveryEndpoint("udp://192.0.2.10:43100")) return 12;
    if (vc::isSupportedDiscoveryEndpoint("http://public.example.net/api")) return 13;
    if (!vc::isSupportedDiscoveryEndpoint("http://127.0.0.1:8080")) return 14;
    if (!vc::isSupportedDiscoveryEndpoint("http://172.16.1.2:8080")) return 15;
    if (vc::isSupportedDiscoveryEndpoint("http://localhost.evil:8080")) return 16;
    if (vc::isSupportedDiscoveryEndpoint("http://10.evil.example:8080")) return 17;
    if (vc::isSupportedDiscoveryEndpoint("http://172.16x.1.2:8080")) return 18;

    vc::PeerTopology expiry;
    o.peer_id = "pending-peer";
    o.observed_at = 10;
    if (!expiry.observe(o, &error)) return 15;
    expiry.expire(100, 20);
    if (!expiry.snapshot().peers.empty()) return 16;

    std::cout << "Peer topology, UTF-8, endpoint policy and revocation tests passed\n";
    return 0;
}
