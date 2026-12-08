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
#include "ice.h"
#include "json.h"
#include "net.h"
#include "protocol.h"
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

    std::string host;
    uint16_t port = 0;
    CHECK(IceAgent::splitServerSpec("stun:stun.l.google.com:19302", host, port));
    CHECK(host == "stun.l.google.com" && port == 19302);
    CHECK(IceAgent::splitServerSpec("turn:relay.example.net:3478", host, port));
    CHECK(host == "relay.example.net" && port == 3478);
    CHECK(IceAgent::splitServerSpec("[2001:db8::1]:3478", host, port));
    CHECK(host == "2001:db8::1" && port == 3478);
    CHECK(IceAgent::splitServerSpec("stun.example.net", host, port) && port == 3478);

    CHECK(IceAgent::candidatePriority(IceCandidateType::Host, 65535) >
          IceAgent::candidatePriority(IceCandidateType::ServerReflexive, 65535));
    CHECK(IceAgent::candidatePriority(IceCandidateType::ServerReflexive, 65535) >
          IceAgent::candidatePriority(IceCandidateType::Relay, 65535));
    CHECK(IceAgent::classifyNat(false, false, false, 0) == "blocked");
    CHECK(IceAgent::classifyNat(true, true, false, 1) == "cone");
    CHECK(IceAgent::classifyNat(true, true, false, 2) == "symmetric");
    CHECK(IceAgent::classifyNat(true, true, true, 1) == "open");
}

static void testStunMappedAddressAndLengths() {
    uint8_t txn[12];
    for (int i = 0; i < 12; ++i) txn[i] = static_cast<uint8_t>(0x10 + i);

    // MAPPED-ADDRESS is plain network byte order; it must not be XOR-decoded.
    uint8_t mapped[32] = {0};
    mapped[0] = 0x01; mapped[1] = 0x01;
    mapped[2] = 0x00; mapped[3] = 0x0C;
    mapped[4] = 0x21; mapped[5] = 0x12; mapped[6] = 0xA4; mapped[7] = 0x42;
    std::memcpy(mapped + 8, txn, 12);
    mapped[20] = 0x00; mapped[21] = 0x01;
    mapped[22] = 0x00; mapped[23] = 0x08;
    mapped[24] = 0x00; mapped[25] = 0x01;
    mapped[26] = 0x9C; mapped[27] = 0x41; // 40001
    mapped[28] = 203; mapped[29] = 0; mapped[30] = 113; mapped[31] = 9;
    std::string ip, err;
    uint16_t port = 0;
    CHECK(IceAgent::parseBindingResponse(mapped, sizeof(mapped), txn, ip, port, &err));
    CHECK(ip == "203.0.113.9" && port == 40001);

    // Declared body length must match the datagram exactly.
    CHECK(!IceAgent::parseBindingResponse(mapped, sizeof(mapped) - 1, txn, ip, port, &err));
    mapped[3] = 0x0D; // non-four-byte-aligned length
    CHECK(!IceAgent::parseBindingResponse(mapped, sizeof(mapped), txn, ip, port, &err));
    mapped[3] = 0x0C;
    mapped[23] = 0x09; // attribute length overruns its padded body
    CHECK(!IceAgent::parseBindingResponse(mapped, sizeof(mapped), txn, ip, port, &err));
    CHECK(!IceAgent::parseBindingResponse(mapped, sizeof(mapped), nullptr, ip, port, &err));

    // A zero-length mapped-address attribute must be rejected before FAMILY
    // is read, rather than indexing beyond the end of the datagram.
    uint8_t empty_attr[24] = {0};
    empty_attr[0] = 0x01; empty_attr[1] = 0x01;
    empty_attr[2] = 0x00; empty_attr[3] = 0x04;
    empty_attr[4] = 0x21; empty_attr[5] = 0x12; empty_attr[6] = 0xA4; empty_attr[7] = 0x42;
    std::memcpy(empty_attr + 8, txn, 12);
    empty_attr[20] = 0x00; empty_attr[21] = 0x01;
    empty_attr[22] = 0x00; empty_attr[23] = 0x00;
    CHECK(!IceAgent::parseBindingResponse(empty_attr, sizeof(empty_attr), txn, ip, port, &err));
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
    CHECK(st.load(&err));
    CHECK(st.accounts.size() == 1);
    Account& a = st.createAccount("Tester");
    CHECK(a.tag.size() == 8);
    st.settings.voice_port = 45222;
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
    CHECK(st2.importContacts(exported, &err) == 1);
    CHECK(st2.contacts.size() == 1);
    CHECK(st2.contacts[0].ip == "10.0.0.5");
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

static void testTwoNodes() {
    setDataDir("/tmp/vc-node-a");
    std::system("rm -rf /tmp/vc-node-a /tmp/vc-node-b");
    Engine a;
    std::string err;
    CHECK(a.init(&err));
    Settings sa = a.settings();
    sa.voice_port = 47001;
    sa.discovery_port = 47011;
    sa.lobby_port = 47021;
    sa.use_subnet_sweep = false;
    sa.use_bootstrap = false;
    sa.known_peers = {"127.0.0.1:47012"};
    a.applySettings(sa);
    a.startServices();

    Engine b;
    setDataDir("/tmp/vc-node-b");
    CHECK(b.init(&err));
    Settings sb = b.settings();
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

    // Chat broadcast.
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
    testJson();
    testStunMappedAddressAndLengths();
    testBase64();
    testGuid();
    testFraming();
    testStore();
    testProxy();
    testTwoNodes();
    if (g_failures == 0) {
        std::printf("ALL CORE TESTS PASSED\n");
        return 0;
    }
    std::printf("%d FAILURES\n", g_failures);
    return 1;
}
