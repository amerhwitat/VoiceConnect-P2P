// Core self-tests: JSON, base64, GUIDs, framing, store round-trip, two-node
// discovery/chat/contact exchange and proxy dialing.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <string>
#include <thread>

#include "audio.h"
#include "engine.h"
#include "discovery.h"
#include "crypto.h"
#include "ice.h"
#include "ice_checklist.h"
#if defined(VOICECONNECT_HAS_LIBJUICE)
#include "ice_transport.h"
#endif
#include "json.h"
#include "net.h"
#include "protocol.h"
#include "room_policy.h"
#include "store.h"
#include "util.h"

using namespace vc;

static int g_failures = 0;

namespace {
void closeSocket(int fd) {
#if defined(_WIN32)
    closesocket(static_cast<SOCKET>(fd));
#else
    ::close(fd);
#endif
}
}  // namespace

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);       \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)


#if defined(VOICECONNECT_HAS_LIBJUICE)
static void testIceTransportAdapter() {
    IceTransportConfig config;
    config.stun_host.clear(); // host-only construction must not require a network
    IceTransport transport(config);
    CHECK(transport.valid());
    CHECK(transport.state() == IceTransportState::Disconnected);
    std::string local;
    std::string remote;
    CHECK(!transport.selectedCandidates(local, remote));

    IceTransportConfig relayConfig;
    relayConfig.stun_host = "stun.example.test";
    relayConfig.turn_servers.push_back(
        {"turn.example.test", 3478, "short-lived-user", "short-lived-password"});
    IceTransport relayTransport(relayConfig);
    CHECK(relayTransport.valid());
    CHECK(relayTransport.state() == IceTransportState::Disconnected);
    CHECK(!relayTransport.relayReady());
    const uint8_t probe = 0x42;
    CHECK(!relayTransport.send(&probe, sizeof(probe)));

    relayConfig.relay_only = true;
    IceTransport relayOnlyTransport(relayConfig);
    CHECK(relayOnlyTransport.valid());
    CHECK(!relayOnlyTransport.relayReady());
    CHECK(!relayOnlyTransport.send(&probe, sizeof(probe)));
    CHECK(!relayOnlyTransport.addRemoteCandidate(
        "candidate:1 1 udp 1 192.0.2.10 5000 typ host"));
}

#endif


static void testAuthenticatedCrypto() {
    crypto::IdentityKeyPair alice;
    crypto::IdentityKeyPair bob;
    std::string error;
    CHECK(crypto::generateIdentity(alice, &error));
    CHECK(error.empty());
    CHECK(crypto::generateIdentity(bob, &error));
    CHECK(alice.public_key != bob.public_key);

    crypto::EphemeralKeyPair aliceEphemeral;
    crypto::EphemeralKeyPair bobEphemeral;
    crypto::HandshakeMessage aliceHello;
    crypto::HandshakeMessage bobHello;
    CHECK(crypto::createHandshake(alice, bob.public_key, aliceEphemeral, aliceHello, &error));
    CHECK(crypto::createHandshake(bob, alice.public_key, bobEphemeral, bobHello, &error));

    auto aliceWire = crypto::encodeHandshake(aliceHello);
    auto bobWire = crypto::encodeHandshake(bobHello);
    crypto::HandshakeMessage parsedAlice;
    crypto::HandshakeMessage parsedBob;
    CHECK(crypto::decodeHandshake(aliceWire.data(), aliceWire.size(), parsedAlice, &error));
    CHECK(crypto::decodeHandshake(bobWire.data(), bobWire.size(), parsedBob, &error));
    auto corrupted = bobWire;
    corrupted.back() ^= 0x80;
    crypto::HandshakeMessage rejected;
    CHECK(!crypto::decodeHandshake(corrupted.data(), corrupted.size(), rejected, &error));

    crypto::SessionKeys aliceKeys;
    crypto::SessionKeys bobKeys;
    CHECK(crypto::deriveSessionKeys(alice.public_key, aliceEphemeral, aliceHello,
                                    parsedBob, true, aliceKeys, &error));
    CHECK(crypto::deriveSessionKeys(bob.public_key, bobEphemeral, bobHello,
                                    parsedAlice, false, bobKeys, &error));
    CHECK(aliceKeys.ready && bobKeys.ready);
    CHECK(aliceKeys.tx == bobKeys.rx);
    CHECK(aliceKeys.rx == bobKeys.tx);

    const std::string message = "encrypted hello مرحبا 🔐";
    const std::string aadText = "room=team;sender=alice;sequence=1";
    std::vector<uint8_t> plaintext(message.begin(), message.end());
    std::vector<uint8_t> aad(aadText.begin(), aadText.end());
    auto packet = crypto::encrypt(aliceKeys.tx, plaintext, aad, &error);
    CHECK(!packet.empty());
    std::vector<uint8_t> decoded;
    CHECK(crypto::decrypt(bobKeys.rx, packet, aad, decoded, &error));
    CHECK(std::string(decoded.begin(), decoded.end()) == message);
    auto tampered = packet;
    tampered.back() ^= 1;
    CHECK(!crypto::decrypt(bobKeys.rx, tampered, aad, decoded, &error));
    CHECK(decoded.empty());

    auto wrongRecipient = parsedBob;
    wrongRecipient.recipient_public_key[0] ^= 1;
    crypto::SessionKeys rejectedKeys;
    CHECK(!crypto::deriveSessionKeys(alice.public_key, aliceEphemeral, aliceHello,
                                     wrongRecipient, true, rejectedKeys, &error));
}

static void testIceChecklist() {
    IceCandidate localA;
    localA.type = IceCandidateType::Host;
    localA.foundation = "local-a";
    localA.address = "10.0.0.2";
    localA.port = 43000;
    localA.priority = 2130706431u;
    IceCandidate remoteA = localA;
    remoteA.foundation = "remote-a";
    remoteA.address = "10.0.0.3";
    remoteA.port = 43001;
    remoteA.priority = 2130706430u;
    IceCandidate remoteB = remoteA;
    remoteB.foundation = "remote-b";
    remoteB.address = "198.51.100.8";
    remoteB.port = 53000;
    remoteB.type = IceCandidateType::ServerReflexive;
    remoteB.priority = 1694498815u;
    IceChecklist checklist(IceRole::Controlling);
    CHECK(checklist.addCandidates({localA}, {remoteA, remoteB}));
    CHECK(!checklist.addCandidates({localA}, {remoteA, remoteB}));
    CHECK(checklist.pairs().size() == 2);
    CHECK(checklist.pairs()[0].priority >= checklist.pairs()[1].priority);
    checklist.start(100);
    auto first = checklist.takeNextCheck(110);
    CHECK(first.has_value());
    CHECK(first->state == IcePairState::InProgress);
    CHECK(!checklist.connected());
    CHECK(checklist.onCheckSucceeded(first->id, 120));
    CHECK(!checklist.connected());
    CHECK(!checklist.nominate("not-a-pair", 121));
    CHECK(checklist.nominate(first->id, 122));
    CHECK(checklist.connected());
    auto selected = checklist.selectedPair();
    CHECK(selected.has_value());
    CHECK(selected->id == first->id);
    CHECK(checklist.refreshConsent(first->id, 130));
    CHECK(checklist.expireConsent(600, 500) == 0);
    CHECK(checklist.expireConsent(700, 500) == 1);
    CHECK(!checklist.connected());

    IceChecklist controlled(IceRole::Controlled);
    CHECK(controlled.addCandidates({localA}, {remoteA}));
    controlled.start(10);
    auto pending = controlled.takeNextCheck(20);
    CHECK(pending.has_value());
    CHECK(controlled.onCheckSucceeded(pending->id, 30, true));
    CHECK(controlled.connected());
    CHECK(!controlled.nominate(pending->id, 31));

    IceChecklist timeout(IceRole::Controlling);
    CHECK(timeout.addCandidates({localA}, {remoteA, remoteB}));
    timeout.start(0);
    auto timed = timeout.takeNextCheck(10);
    CHECK(timed.has_value());
    CHECK(timeout.expireChecks(1011, 1000) == 1);
    CHECK(timeout.pairs()[0].state == IcePairState::Failed);
    CHECK(timeout.takeNextCheck(1012).has_value());
    CHECK(IceChecklist::pairPriority(100, 200) != IceChecklist::pairPriority(200, 100));
}

static void testIceStun() {
    uint8_t txn[12];
    for (int i = 0; i < 12; ++i) txn[i] = static_cast<uint8_t>(0xA0 + i);
    const auto req = IceAgent::buildBindingRequest(txn);
    CHECK(req.size() == 20);
    CHECK(req[0] == 0x00 && req[1] == 0x01);              // binding request
    CHECK(req[4] == 0x21 && req[5] == 0x12 && req[6] == 0xA4 && req[7] == 0x42);
    CHECK(std::memcmp(req.data() + 8, txn, 12) == 0);

    // Hand-built binding success with XOR-MAPPED-ADDRESS 203.0.113.7:43001.
    uint8_t resp[32] = {0};
    resp[0] = 0x01; resp[1] = 0x01;                        // binding success
    resp[2] = 0x00; resp[3] = 0x0C;                        // 12 bytes of attrs
    resp[4] = 0x21; resp[5] = 0x12; resp[6] = 0xA4; resp[7] = 0x42;
    std::memcpy(resp + 8, txn, 12);
    resp[20] = 0x00; resp[21] = 0x20;                      // XOR-MAPPED-ADDRESS
    resp[22] = 0x00; resp[23] = 0x08;
    resp[24] = 0x00; resp[25] = 0x01;                      // family IPv4
    const uint16_t xport = static_cast<uint16_t>(43001 ^ 0x2112);
    resp[26] = static_cast<uint8_t>(xport >> 8);
    resp[27] = static_cast<uint8_t>(xport & 0xFF);
    const uint8_t ip[4] = {203, 0, 113, 7};
    const uint8_t key[4] = {0x21, 0x12, 0xA4, 0x42};
    for (int i = 0; i < 4; ++i) resp[28 + i] = static_cast<uint8_t>(ip[i] ^ key[i]);
    std::string outIp;
    uint16_t outPort = 0;
    std::string err;
    CHECK(IceAgent::parseBindingResponse(resp, sizeof(resp), txn, outIp, outPort, &err));
    CHECK(outIp == "203.0.113.7");
    CHECK(outPort == 43001);

    // Wrong transaction id must be rejected (prevents cross-talk on shared sockets).
    uint8_t other[12] = {0};
    CHECK(!IceAgent::parseBindingResponse(resp, sizeof(resp), other, outIp, outPort));
    // Truncated datagram must not crash.
    CHECK(!IceAgent::parseBindingResponse(resp, 10, txn, outIp, outPort));

    // A response must describe exactly the received datagram and use the
    // protocol-required four-byte body alignment.
    uint8_t malformed[33] = {0};
    std::memcpy(malformed, resp, sizeof(resp));
    CHECK(!IceAgent::parseBindingResponse(malformed, sizeof(malformed), txn, outIp, outPort));
    malformed[2] = 0x00;
    malformed[3] = 0x0B;  // non-four-byte-aligned body
    CHECK(!IceAgent::parseBindingResponse(malformed, 31, txn, outIp, outPort));
    malformed[2] = 0x00;
    malformed[3] = 0x20;  // claims bytes that were not received
    CHECK(!IceAgent::parseBindingResponse(malformed, 31, txn, outIp, outPort));

    std::string host;
    uint16_t port = 0;
    CHECK(IceAgent::splitServerSpec("stun:stun.l.google.com:19302", host, port));
    CHECK(host == "stun.l.google.com" && port == 19302);
    CHECK(IceAgent::splitServerSpec("turn:relay.example.net:3478", host, port));
    CHECK(host == "relay.example.net" && port == 3478);
    CHECK(IceAgent::splitServerSpec("[2001:db8::1]:3478", host, port));
    CHECK(host == "2001:db8::1" && port == 3478);
    CHECK(IceAgent::splitServerSpec("stun.example.net", host, port) && port == 3478);
    CHECK(IceAgent::splitServerSpec("stun:/stun.example.net:3478", host, port));
    CHECK(host == "stun.example.net" && port == 3478);
    CHECK(IceAgent::splitServerSpec("turn://relay.example.net:5349", host, port));
    CHECK(host == "relay.example.net" && port == 5349);
    CHECK(!IceAgent::splitServerSpec("turn:relay.example.net:0", host, port));
    CHECK(!IceAgent::splitServerSpec("turn:relay.example.net:65536", host, port));
    CHECK(!IceAgent::splitServerSpec("turn:relay.example.net:3478junk", host, port));
    CHECK(!IceAgent::splitServerSpec("turn:[2001:db8::1]garbage", host, port));

    CHECK(IceAgent::candidatePriority(IceCandidateType::Host, 65535) >
          IceAgent::candidatePriority(IceCandidateType::ServerReflexive, 65535));
    CHECK(IceAgent::candidatePriority(IceCandidateType::ServerReflexive, 65535) >
          IceAgent::candidatePriority(IceCandidateType::Relay, 65535));
    CHECK(IceAgent::classifyNat(false, false, false, 0) == "blocked");
    CHECK(IceAgent::classifyNat(true, true, false, 1) == "cone");
    CHECK(IceAgent::classifyNat(true, true, false, 2) == "symmetric");
    CHECK(IceAgent::classifyNat(true, true, true, 1) == "open");
}

static void testIpv4Policy() {
    // Literal handling and IPv4-first resolution.
    CHECK(isIpv4Literal("192.0.2.10"));
    CHECK(!isIpv4Literal("2001:db8::1"));
    CHECK(isIpv6Literal("2001:db8::1"));
    const auto local = resolveHost("localhost", 0);
    CHECK(!local.empty());
    if (!local.empty()) CHECK(!isIpv6Literal(local.front()));  // IPv4 preferred
    const auto only6 = resolveHost("localhost", 0, false);
    CHECK(!only6.empty());
    const auto ifs = localInterfaces();
    bool onlyAfterV4 = true;
    bool seen6 = false;
    for (const auto& ni : ifs) {
        if (ni.family == 6) seen6 = true;
        else if (seen6) onlyAfterV4 = false;
    }
    CHECK(onlyAfterV4);  // sorted IPv4 first
    const Settings def;
    CHECK(def.ip_family == "ipv4");
    CHECK(def.signaling_url.empty());  // no dead hosted default
    const auto round = Settings::fromJson(def.toJson());
    CHECK(round.ip_family == "ipv4");
    CHECK(round.stun_servers.size() == def.stun_servers.size());
    CHECK(!round.smart_learning_enabled);  // learning is opt-in by default
    CHECK(round.bootstrap_servers == def.bootstrap_servers);
    Settings endpoints = def;
    endpoints.bootstrap_servers = {"bootstrap-a.example:43100", "bootstrap-b.example:43100"};
    const Settings endpointsRoundTrip = Settings::fromJson(endpoints.toJson());
    CHECK(endpointsRoundTrip.bootstrap_servers.size() == 2);
    CHECK(endpointsRoundTrip.bootstrap_servers[1] == "bootstrap-b.example:43100");
    Settings learned = def;
    learned.smart_learning_enabled = true;
    CHECK(Settings::fromJson(learned.toJson()).smart_learning_enabled);
}

static void testRoomDirectoryAndDiscoveryCache() {

    CHECK(isValidDiscoveryUtf8("مرحبا"));
    CHECK(isValidDiscoveryUtf8("peer 😀"));
    CHECK(!isValidDiscoveryUtf8(std::string({static_cast<char>(0xC0), static_cast<char>(0xAF)}))); // overlong encoding
    CHECK(!isValidDiscoveryUtf8(std::string({static_cast<char>(0xED), static_cast<char>(0xA0), static_cast<char>(0x80)}))); // UTF-16 surrogate
    CHECK(!isValidDiscoveryUtf8(std::string({static_cast<char>(0xF4), static_cast<char>(0x90), static_cast<char>(0x80), static_cast<char>(0x80)}))); // > U+10FFFF
    CHECK(!isValidDiscoveryUtf8(std::string({static_cast<char>(0xE2), static_cast<char>(0x28), static_cast<char>(0xA1)}))); // invalid continuation

    CHECK(isValidPeerEndpoint("192.0.2.10"));
    CHECK(isValidPeerEndpoint("192.0.2.10:65535"));
    CHECK(isValidPeerEndpoint("2001:db8::1"));
    CHECK(isValidPeerEndpoint("[2001:db8::1]:3478"));
    CHECK(!isValidPeerEndpoint("192.0.2.10:0"));
    CHECK(!isValidPeerEndpoint("192.0.2.10:65536"));
    CHECK(!isValidPeerEndpoint("192.0.2.10:4294967297")); // parser overflow must not wrap to port 1
    CHECK(!isValidPeerEndpoint("192.0.2.10:+80"));
    CHECK(!isValidPeerEndpoint("[2001:db8::1]3478"));
    CHECK(!isValidPeerEndpoint("peer.example:3478")); // no unverified DNS endpoint
    CHECK(!isValidPeerEndpoint("192.0.2.10:3478junk"));

    const std::string body =
        R"({"version":1,"rooms":[{"room":"team-room_1","peerCount":3,"updatedAt":1800000000000}]})";
    std::vector<DiscoveredRoom> rooms;
    std::string error;
    CHECK(RoomDirectoryClient::parseDirectory(body, rooms, &error));
    CHECK(rooms.size() == 1);
    CHECK(rooms[0].room_id == "team-room_1");
    CHECK(rooms[0].peer_count == 3);
    CHECK(rooms[0].expires_at > rooms[0].updated_at);
    CHECK(!RoomDirectoryClient::parseDirectory(
        R"({"version":1,"rooms":[{"room":"bad room","peerCount":1,"updatedAt":1800000000000}]})",
        rooms, &error));

    std::vector<DiscoveredPeer> internetPeers;
    const std::string peerBody =
        R"({"version":1,"peers":[{"peerId":"internet-peer-1","displayName":"Remote Peer","endpoint":"203.0.113.44","latitude":50.85,"longitude":4.35,"lastSeenAt":1800000000000,"expiresAt":1800000120000}]})";
    CHECK(RoomDirectoryClient::parsePeerDirectory(peerBody, internetPeers, &error));
    CHECK(internetPeers.size() == 1);
    CHECK(internetPeers[0].trust == DiscoveryTrust::Pending);
    CHECK(internetPeers[0].endpoint == "203.0.113.44");
    CHECK(internetPeers[0].has_location);
    CHECK(internetPeers[0].latitude == 50.85);
    CHECK(internetPeers[0].longitude == 4.35);

    // Trust is opt-in, bound to the presented key fingerprint, and revocation
    // survives cache serialization and later rediscovery.
    DiscoveryCache trustCache;
    DiscoveredPeer observed = internetPeers[0];
    observed.public_key_fingerprint = std::string(64, 'a');
    CHECK(trustCache.observePeer(observed));
    CHECK(!trustCache.approvePeer(observed.peer_id, std::string(64, 'b')));
    CHECK(trustCache.approvePeer(observed.peer_id, std::string(64, 'a')));
    CHECK(trustCache.peers[0].trust == DiscoveryTrust::Approved);
    DiscoveredPeer sameKey = observed;
    sameKey.last_seen_at += 1000;
    sameKey.expires_at += 1000;
    CHECK(trustCache.observePeer(sameKey));
    CHECK(trustCache.peers[0].trust == DiscoveryTrust::Approved);
    DiscoveredPeer changedKey = sameKey;
    changedKey.public_key_fingerprint = std::string(64, 'c');
    changedKey.last_seen_at += 1000;
    changedKey.expires_at += 1000;
    CHECK(trustCache.observePeer(changedKey));
    CHECK(trustCache.peers[0].trust == DiscoveryTrust::Pending);
    CHECK(trustCache.revokePeer(observed.peer_id));
    CHECK(trustCache.peers[0].trust == DiscoveryTrust::Blocked);
    Json trustJson = trustCache.toJson();
    DiscoveryCache restoredTrust = DiscoveryCache::fromJson(Json::parse(trustJson.dump(), &error), &error);
    CHECK(error.empty());
    CHECK(restoredTrust.revoked_peer_ids.size() == 1);
    CHECK(restoredTrust.peers[0].trust == DiscoveryTrust::Blocked);
    changedKey.last_seen_at += 1000;
    changedKey.expires_at += 1000;
    CHECK(restoredTrust.observePeer(changedKey));
    CHECK(restoredTrust.peers[0].trust == DiscoveryTrust::Blocked);
    CHECK(!restoredTrust.approvePeer(changedKey.peer_id, changedKey.public_key_fingerprint));
    CHECK(!restoredTrust.revokePeer("bad peer"));
    CHECK(!RoomDirectoryClient::parsePeerDirectory(
        R"({"version":1,"peers":[{"peerId":"bad peer","displayName":"Bad","lastSeenAt":1800000000000,"expiresAt":1800000120000}]})",
        internetPeers, &error));
    CHECK(!RoomDirectoryClient::parsePeerDirectory(
        R"({"version":1,"peers":[{"peerId":"peer-bad-ip","endpoint":"not-an-ip","lastSeenAt":1800000000000,"expiresAt":1800000120000}]})",
        internetPeers, &error));
    CHECK(!RoomDirectoryClient::parsePeerDirectory(
        R"({"version":1,"peers":[{"peerId":"peer-bad-geo","latitude":91,"longitude":0,"lastSeenAt":1800000000000,"expiresAt":1800000120000}]})",
        internetPeers, &error));

    bool transport_called = false;
    RoomDirectoryClient client([&](const std::string& method, const std::string& url,
                                   const std::string& token, const std::string& requestBody,
                                   std::string& response, std::string* transport_error) {
        transport_called = true;
        CHECK(url == "https://directory.example.test/v1/discovery/rooms");
        CHECK(token == std::string(40, 't'));
        if (method == "GET") {
            CHECK(requestBody.empty());
            response = body;
        } else {
            CHECK(method == "POST");
            Json request = Json::parse(requestBody, transport_error);
            CHECK(request.getString("room") == "team-room_1");
            CHECK(request.getString("clientId") == "native-client");
            response = R"({"ok":true,"room":"team-room_1","expiresAt":1800000120000})";
        }
        if (transport_error) transport_error->clear();
        return true;
    });
    CHECK(client.fetch("https://directory.example.test/v1/discovery/rooms",
                       std::string(40, 't'), rooms, &error));
    CHECK(transport_called);
    int64_t publishExpiry = 0;
    CHECK(client.publishRoom("https://directory.example.test/v1/discovery/rooms",
        std::string(40, 't'), "team-room_1", "native-client", true, &publishExpiry, &error));
    CHECK(publishExpiry == 1800000120000LL);
    CHECK(!client.fetch("http://directory.example.test/v1/discovery/rooms",
                        std::string(40, 't'), rooms, &error));
    CHECK(!client.fetch("https://user:pass@directory.example.test/rooms",
                        std::string(40, 't'), rooms, &error));

    DiscoveryCache cache;
    cache.updated_at = 1800000000000LL;
    cache.rooms = rooms;
    DiscoveredPeer peer;
    peer.peer_id = "peer_123";
    peer.display_name = "Test peer";
    peer.source = "authenticated-rendezvous";
    peer.trust = DiscoveryTrust::Pending;
    peer.last_seen_at = 1800000000000LL;
    peer.expires_at = 1800000300000LL;
    cache.peers.push_back(peer);
    NetworkObservation observation;
    observation.method = "stun";
    observation.address = "203.0.113.10";
    observation.address_family = "ipv4";
    observation.observed_at = 1800000000000LL;
    observation.expires_at = 1800000300000LL;
    observation.user_opt_in = true;
    cache.network_observations.push_back(observation);
    cache.model_features.sample_count = 5;
    cache.model_features.direct_success = 4;
    cache.model_features.relay_success = 1;
    cache.model_features.discovery_latency_bucket = "100-500ms";

    Json encoded = cache.toJson();
    DiscoveryCache decoded = DiscoveryCache::fromJson(
        Json::parse(encoded.dump(), &error), &error);
    CHECK(error.empty());
    CHECK(decoded.peers.size() == 1);
    CHECK(decoded.peers[0].trust == DiscoveryTrust::Pending);
    CHECK(decoded.rooms.size() == 1);
    CHECK(decoded.network_observations.size() == 1);
    CHECK(decoded.model_features.sample_count == 5);
    decoded.pruneExpired(1800000400000LL);
    CHECK(decoded.peers.empty() && decoded.rooms.empty());
    CHECK(decoded.network_observations.empty());

    const std::string dir = "/tmp/vc-test-discovery-store";
    setDataDir(dir);
    std::system(("rm -rf " + dir).c_str());
    Store store;
    CHECK(store.load(&error));
    CHECK(store.mergeRoomDirectory(body, &error));
    CHECK(store.mergePeerDirectory(peerBody, &error));
    CHECK(store.saveDiscoveryCache());
    Store restored;
    CHECK(restored.load(&error));
    const auto restoredCache = restored.discoveryCacheSnapshot();
    CHECK(restoredCache.rooms.size() == 1);
    CHECK(restoredCache.rooms[0].room_id == "team-room_1");
    CHECK(restoredCache.peers.size() == 1);
    CHECK(restoredCache.peers[0].trust == DiscoveryTrust::Pending);
    CHECK(restoredCache.peers[0].endpoint == "203.0.113.44");
    CHECK(restoredCache.peers[0].has_location);
    CHECK(restoredCache.peers[0].latitude == 50.85);
    CHECK(restored.mergePeerDirectory(
        R"({"version":1,"peers":[{"peerId":"internet-peer-1","displayName":"Remote Peer","endpoint":"203.0.113.44","lastSeenAt":1800000000000,"expiresAt":1800000120000}]})", &error));
    CHECK(!restored.discoveryCacheSnapshot().peers[0].has_location);
}


static void testGroupRoomPolicy() {
    RoomPolicy room;
    CHECK(room.create("team-room", "owner-1", 8));
    CHECK(!room.create("other-room", "owner-2", 8));
    CHECK(room.requestJoin("alice", 100));
    CHECK(!room.canPost("alice", 100));
    CHECK(!room.approve("alice", "alice", 101));
    CHECK(room.approve("owner-1", "alice", 102));
    CHECK(room.canPost("alice", 102));
    CHECK(room.promoteModerator("owner-1", "alice"));
    CHECK(!room.promoteModerator("alice", "bob"));
    CHECK(room.invite("alice", "bob"));
    CHECK(room.approve("alice", "bob", 103));
    CHECK(!room.ban("alice", "owner-1"));
    CHECK(room.mute("alice", "bob", 200));
    CHECK(!room.canPost("bob", 150));
    CHECK(room.canPost("bob", 200));
    CHECK(room.unmute("alice", "bob"));
    CHECK(room.kick("alice", "bob"));
    CHECK(room.find("bob") == nullptr);
    CHECK(room.requestJoin("bob", 201));
    CHECK(room.approve("owner-1", "bob", 202));
    CHECK(room.ban("owner-1", "bob"));
    CHECK(!room.requestJoin("bob", 203));
    CHECK(room.unban("owner-1", "bob"));
    CHECK(room.requestJoin("bob", 204));
    CHECK(room.approve("owner-1", "bob", 205));
    Json encoded = room.toJson();
    std::string error;
    RoomPolicy restored = RoomPolicy::fromJson(Json::parse(encoded.dump(), &error), &error);
    CHECK(error.empty());
    CHECK(restored.roomId() == "team-room");
    CHECK(restored.ownerId() == "owner-1");
    CHECK(restored.find("alice") != nullptr);
    CHECK(restored.find("bob") != nullptr);
    CHECK(restored.canPost("bob", 206));
    CHECK(!RoomPolicy::fromJson(Json::parse(R"({"version":1})"), &error).find("owner-1"));
}

static void testJson() {
    std::string err;
    Json j = Json::parse(R"({"a":1,"b":[true,null,"x\n"],"c":{"d":-2.5}})", &err);
    CHECK(err.empty());
    CHECK(j["a"].asInt() == 1);
    CHECK(j["b"].size() == 3);
    CHECK(j["b"].at(2).asString() == "x\n");
    CHECK(j["c"]["d"].asDouble() == -2.5);
    Json round = Json::parse(j.dump(), &err);
    CHECK(err.empty());
    CHECK(round["c"]["d"].asDouble() == -2.5);
    CHECK(Json::parse("{bad}").isNull());
}

static void testBase64() {
    std::vector<uint8_t> data{0, 1, 2, 250, 251, 252, 253};
    auto enc = base64Encode(data);
    auto dec = base64Decode(enc);
    CHECK(dec == data);
    CHECK(base64Encode({}) == "");
    CHECK(base64Decode("aGVsbG8=") == std::vector<uint8_t>({'h', 'e', 'l', 'l', 'o'}));
}

static void testGuid() {
    std::string a = makeGuid(), b = makeGuid();
    CHECK(a.size() == 36);
    CHECK(a != b);
    CHECK(shortGuid(a).size() == 8);
    CHECK(guidLow64(a) != 0);
}

static void testFraming() {
    Account me;
    me.guid = makeGuid();
    me.nickname = "Nova";
    me.tag = shortGuid(me.guid);
    Settings s;
    auto pkt = buildDiscover(me, s, 42, "Room", 2, 16, 7);
    Packet p;
    CHECK(parsePacket(pkt.data(), pkt.size(), p));
    CHECK(p.type == PKT_DISCOVER);
    CHECK(p.src_guid_low == guidLow64(me.guid));
    PacketReader r(reinterpret_cast<const uint8_t*>(p.payload.data()), p.payload.size());
    CHECK(r.str8() == me.guid);
    CHECK(r.str8() == "Nova#" + me.tag);
    CHECK(r.u8() == 0);
    CHECK(r.u16() == s.voice_port);
    CHECK(r.u16() == s.presence_port);
    CHECK(r.u8() == 1);
    CHECK(r.u32() == 42);
    CHECK(r.str8() == "Room");
    CHECK(r.ok());

    auto text = buildText(me, "hello \xF0\x9F\x8E\xA7", 9);
    Packet tp;
    CHECK(parsePacket(text.data(), text.size(), tp));
    PacketReader tr(reinterpret_cast<const uint8_t*>(tp.payload.data()), tp.payload.size());
    CHECK(tr.str16() == "hello \xF0\x9F\x8E\xA7");
}

static void testStore() {
    std::string dir = "/tmp/vc-test-store";
    setDataDir(dir);
    std::system(("rm -rf " + dir).c_str());
    Store st;
    std::string err;
    CHECK(!st.settings.allow_legacy_plaintext);
    CHECK(st.load(&err));
    CHECK(!st.settings.allow_legacy_plaintext);
    CHECK(st.accounts.size() == 1);
    Account& a = st.createAccount("Tester");
    CHECK(a.tag.size() == 8);
    st.settings.voice_port = 45222;
    st.settings.allow_legacy_plaintext = true;
    CHECK(st.saveSettings());
    Contact c;
    c.guid = makeGuid();
    c.nickname = "Friend#12345678";
    c.ip = "10.0.0.5";
    c.voice_port = 43000;
    st.upsertContact(c);
    CHECK(st.contacts.size() == 1);
    std::string exported = st.exportContacts();
    Store st2;
    setDataDir(dir + "2");
    std::system(("rm -rf " + dir + "2").c_str());
    CHECK(st2.load(&err));
    CHECK(!st2.settings.allow_legacy_plaintext);
    CHECK(st2.importContacts(exported, &err) == 1);
    CHECK(st2.contacts.size() == 1);
    CHECK(st2.contacts[0].ip == "10.0.0.5");

    setDataDir(dir);
    Peer cached;
    cached.guid = makeGuid();
    cached.nickname = "Remembered peer";
    cached.ip = "192.0.2.44";
    cached.voice_port = 43000;
    cached.presence_port = 43100;
    cached.lobby_id = 77;
    cached.last_seen_ms = 123456;
    st.peer_cache.push_back(cached);
    CHECK(st.savePeerCache());
    setDataDir(dir);
    Store st3;
    CHECK(st3.load(&err));
    CHECK(st3.peer_cache.size() == 1);
    CHECK(!st3.observeSmartEvent("chat_sent"));  // opt-in gate is enforced
    st3.settings.smart_learning_enabled = true;
    CHECK(st3.observeSmartEvent("chat_sent"));
    CHECK(st3.observeSmartEvent("call_started"));
    CHECK(st3.smart_profile.chat_sent == 1);
    CHECK(st3.smart_profile.calls_started == 1);
    CHECK(st3.smart_rnn.observations() == 2);
    Store st4;
    CHECK(st4.load(&err));
    CHECK(st4.smart_profile.chat_sent == 1);
    CHECK(st4.smart_profile.calls_started == 1);
    CHECK(st4.smart_rnn.observations() == 2);
    CHECK(st4.smart_rnn.predictNext() >= 0 && st4.smart_rnn.predictNext() < 3);
    CHECK(st4.resetSmartModel());
    CHECK(st4.smart_profile.chat_sent == 0);
    Store st5;
    CHECK(st5.load(&err));
    CHECK(st5.smart_profile.chat_sent == 0);
    CHECK(st5.smart_rnn.observations() == 0);
    if (!st3.peer_cache.empty()) {
        CHECK(st3.peer_cache[0].guid == cached.guid);
        CHECK(st3.peer_cache[0].ip == "192.0.2.44");
        CHECK(st3.peer_cache[0].voice_port == 43000);
        CHECK(!st3.peer_cache[0].online);
    }
}

static void testProxy() {
    // Minimal SOCKS5 server that accepts CONNECT and immediately closes.
    netInit();
    UdpSocket placeholder;
    (void)placeholder;
    int listener = static_cast<int>(::socket(AF_INET, SOCK_STREAM, 0));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    CHECK(::bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    socklen_t len = sizeof(addr);
    getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &len);
    const uint16_t port = ntohs(addr.sin_port);
    ::listen(listener, 4);
    std::atomic<bool> ok{false};
    std::thread server([&]() {
        int c = ::accept(listener, nullptr, nullptr);
        if (c < 0) return;
        char buf[64];
        const int n = static_cast<int>(::recv(c, buf, sizeof(buf), 0));
        if (n >= 3 && buf[0] == 5) {
            char sel[2] = {5, 0};
            ::send(c, sel, 2, 0);
            char req[512];
            const int m = static_cast<int>(::recv(c, req, sizeof(req), 0));
            if (m > 4 && req[0] == 5 && req[1] == 1) {
                char rep[10] = {5, 0, 0, 1, 127, 0, 0, 1, 0, 0};
                ::send(c, rep, 10, 0);
                ok = true;
            }
        }
        closeSocket(c);
    });
    Settings s;
    s.proxy_type = "socks5";
    s.proxy_host = "127.0.0.1";
    s.proxy_port = port;
    std::string err;
    int fd = tcpConnectViaProxy("127.0.0.1", 9, s, 2000, &err);
    CHECK(fd >= 0);
    if (fd >= 0) closeSocket(fd);
    server.join();
    closeSocket(listener);
    CHECK(ok.load());
}


static void testHttpMethods() {
    netInit(); int listener=static_cast<int>(::socket(AF_INET,SOCK_STREAM,0));
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);addr.sin_port=0;
    CHECK(::bind(listener,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==0);
    socklen_t len=sizeof(addr);getsockname(listener,reinterpret_cast<sockaddr*>(&addr),&len);
    const uint16_t port=ntohs(addr.sin_port);::listen(listener,4);std::atomic<int> seen{0};
    std::thread server([&](){for(int i=0;i<3;++i){int c=static_cast<int>(::accept(listener,nullptr,nullptr));if(c<0)return;
      std::string req;char ch=0;while(req.size()<8192){int n=static_cast<int>(::recv(c,&ch,1,0));if(n<=0)break;req.push_back(ch);if(req.size()>=4&&req.compare(req.size()-4,4,"\r\n\r\n")==0)break;}
      if(req.rfind("POST ",0)==0) {
        const auto pos=req.find("Content-Length: ");
        if(pos!=std::string::npos) {
          const auto end=req.find("\\r\\n",pos);
          const size_t bodySize=static_cast<size_t>(std::stoul(req.substr(pos+16,end-(pos+16))));
          size_t received=0;char bodyBuf[256];
          while(received<bodySize) { const int n=static_cast<int>(::recv(c,bodyBuf,static_cast<int>((std::min)(sizeof(bodyBuf),bodySize-received)),0)); if(n<=0)break; received+=static_cast<size_t>(n); }
        }
      }
      if(req.rfind("GET ",0)==0||req.rfind("POST ",0)==0||req.rfind("HEAD ",0)==0)++seen;
      const bool head=req.rfind("HEAD ",0)==0;const std::string res=head?"HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n":"HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
      ::send(c,res.data(),static_cast<int>(res.size()),0);closeSocket(c);}});
    Settings s;std::string body,error;int code=0;const std::string url="http://127.0.0.1:"+std::to_string(port)+"/relay";
    CHECK(httpRequest("GET",url,"",s,body,&code,&error));CHECK(code==200);CHECK(body=="ok");
    CHECK(httpRequest("POST",url,R"({"peer":1})",s,body,&code,&error));CHECK(code==200);
    CHECK(httpRequest("HEAD",url,"",s,body,&code,&error));CHECK(code==200);
    server.join();closeSocket(listener);CHECK(seen.load()==3);
    CHECK(!httpRequest("DELETE",url,"",s,body,&code,&error));
}

static void testTwoNodes() {
    setDataDir("/tmp/vc-node-a");
    std::system("rm -rf /tmp/vc-node-a /tmp/vc-node-b");
    Engine a;
    std::string err;
    CHECK(a.init(&err));
    Settings sa = a.settings();
    CHECK(!sa.allow_legacy_plaintext);
    sa.voice_port = 47001;
    sa.discovery_port = 47011;
    sa.lobby_port = 47021;
    sa.use_subnet_sweep = false;
    sa.use_bootstrap = false;
    sa.known_peers = {"127.0.0.1:47012"};
    a.applySettings(sa);
    a.startServices();

    // Configured loopback peers must be resolved on the first resolver pass,
    // not after the 60-second refresh interval.
    std::this_thread::sleep_for(std::chrono::milliseconds(700));

    Engine b;
    setDataDir("/tmp/vc-node-b");
    CHECK(b.init(&err));
    Settings sb = b.settings();
    CHECK(!sb.allow_legacy_plaintext);
    sb.voice_port = 47002;
    sb.discovery_port = 47012;
    sb.lobby_port = 47022;
    sb.use_subnet_sweep = false;
    sb.use_bootstrap = false;
    sb.known_peers = {"127.0.0.1:47011"};
    b.applySettings(sb);
    b.startServices();

    // Wait for discovery.
    bool found = false;
    for (int i = 0; i < 60 && !found; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        auto peers = a.peers();
        found = !peers.empty();
    }
    CHECK(found);
    auto peersA = a.peers();
    if (!peersA.empty()) {
        CHECK(peersA[0].guid == b.store().activeAccount()->guid);
        CHECK(peersA[0].voice_port == 47002);
    }

    // Secure-required defaults must not emit or accept legacy plaintext chat.
    b.sendText("must not leak in default secure mode", "");
    UdpSocket legacyProbe;
    std::string probeError;
    CHECK(legacyProbe.open(0, &probeError));
    const auto legacyPacket = buildText(*b.store().activeAccount(), "legacy inbound probe", 999);
    CHECK(legacyProbe.sendTo("127.0.0.1", 47011, legacyPacket.data(), legacyPacket.size()));
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    CHECK(a.threadMessages("global").empty());
    CHECK(b.threadMessages("global").empty());
    legacyProbe.close();

    // Explicit compatibility-only opt-in is used solely to retain the legacy
    // two-node interoperability test; it is not secure transport acceptance.
    sa.allow_legacy_plaintext = true;
    a.applySettings(sa);
    sb.allow_legacy_plaintext = true;
    b.applySettings(sb);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));

    // Chat broadcast in explicitly enabled legacy compatibility test mode.
    const size_t before = a.threadMessages("global").size();
    b.sendText("ping from B", "");
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    auto msgs = a.threadMessages("global");
    CHECK(msgs.size() > before);
    if (!msgs.empty()) CHECK(msgs.back().text == "ping from B");

    // Contact exchange.
    const std::string bGuid = b.store().activeAccount()->guid;
    a.requestContactCard(bGuid);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    CHECK(a.store().findContact(bGuid) != nullptr);

    // Lobby hosting / discovery.
    CHECK(a.hostLobby("Test Room", 8, true));
    bool lobbySeen = false;
    for (int i = 0; i < 40 && !lobbySeen; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for (const auto& l : b.lobbies())
            if (l.id == a.myLobbyId()) lobbySeen = true;
    }
    CHECK(lobbySeen);

    b.stopServices();
    a.stopServices();
}

int main() {
    testRoomDirectoryAndDiscoveryCache();
    testGroupRoomPolicy();
    testIceStun();
    testIceChecklist();
    testAuthenticatedCrypto();
#if defined(VOICECONNECT_HAS_LIBJUICE)
    testIceTransportAdapter();
#endif
    testIpv4Policy();
    testJson();
    testBase64();
    testGuid();
    testFraming();
    testStore();
    testProxy();
    testHttpMethods();
    testTwoNodes();
    if (g_failures == 0) {
        std::printf("ALL CORE TESTS PASSED\n");
        return 0;
    }
    std::printf("%d FAILURES\n", g_failures);
    return 1;
}
