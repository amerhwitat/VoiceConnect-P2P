// Core self-tests: JSON, base64, GUIDs, framing, store round-trip, two-node
// discovery/chat/contact exchange and proxy dialing.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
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
#include "json.h"
#include "net.h"
#include "protocol.h"
#include "store.h"
#include "util.h"

using namespace vc;

#if defined(_WIN32)
using TestSocket = SOCKET;
static void closeTestSocket(TestSocket socket) { if (socket != INVALID_SOCKET) ::closesocket(socket); }
#else
using TestSocket = int;
static void closeTestSocket(TestSocket socket) { if (socket >= 0) ::close(socket); }
#endif

static int g_failures = 0;
static std::string tempPath(const std::string& name) { return (std::filesystem::temp_directory_path() / name).string(); }
static void removePath(const std::string& path) { std::error_code ec; std::filesystem::remove_all(path, ec); }

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);       \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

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

static void testDiscoveryDefaultsAreOptIn() {
    Settings s;
    CHECK(!s.auto_discover);
    CHECK(!s.use_broadcast);
    CHECK(!s.use_multicast);
    CHECK(!s.use_subnet_sweep);
    CHECK(!s.use_bootstrap);
    CHECK(s.bootstrap_servers.empty());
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
    std::string dir = tempPath("vc-test-store");
    setDataDir(dir);
    removePath(dir);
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
    removePath(dir + "2");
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
    TestSocket listener = ::socket(AF_INET, SOCK_STREAM, 0);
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
        TestSocket c = ::accept(listener, nullptr, nullptr);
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
        closeTestSocket(c);
    });
    Settings s;
    s.proxy_type = "socks5";
    s.proxy_host = "127.0.0.1";
    s.proxy_port = port;
    std::string err;
    int fd = tcpConnectViaProxy("127.0.0.1", 9, s, 2000, &err);
    CHECK(fd >= 0);
    if (fd >= 0) closeTestSocket(static_cast<TestSocket>(fd));
    server.join();
    closeTestSocket(listener);
    CHECK(ok.load());
}

static void testTwoNodes() {
    const std::string nodeA = tempPath("vc-node-a");
    const std::string nodeB = tempPath("vc-node-b");
    removePath(nodeA); removePath(nodeB);
    setDataDir(nodeA);
    Engine a;
    std::string err;
    CHECK(a.init(&err));
    Settings sa = a.settings();
    sa.voice_port = 47001;
    sa.discovery_port = 47011;
    sa.lobby_port = 47021;
    sa.use_subnet_sweep = false;
    sa.auto_discover = true;
    sa.use_bootstrap = false;
    sa.known_peers = {"127.0.0.1:47012"};
    a.applySettings(sa);
    a.startServices();

    Engine b;
    setDataDir(nodeB);
    CHECK(b.init(&err));
    Settings sb = b.settings();
    sb.voice_port = 47002;
    sb.discovery_port = 47012;
    sb.lobby_port = 47022;
    sb.use_subnet_sweep = false;
    sb.auto_discover = true;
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
    testBase64();
    testGuid();
    testDiscoveryDefaultsAreOptIn();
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
