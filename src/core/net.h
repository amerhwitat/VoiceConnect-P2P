// VoiceConnect P2P - UDP/TCP socket helpers, interface enumeration, discovery
// targets and proxy (HTTP CONNECT / SOCKS5) dialing.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "model.h"

namespace vc {

void netInit();
void netShutdown();

struct UdpSocket {
#if defined(_WIN32)
    uintptr_t handle = ~uintptr_t(0);
    uintptr_t handle6 = ~uintptr_t(0);
#else
    int handle = -1;
    int handle6 = -1;
#endif
    uint16_t port = 0;

    // Opens an IPv4 socket and, when the host supports it, a matching
    // IPv6 socket bound to the same port (dual stack, IPv4 preferred).
    bool open(uint16_t bindPort, std::string* error = nullptr);
    bool dualStack() const;
    void close();
    bool valid() const;
    bool setBroadcast(bool enable);
    bool joinMulticast(const std::string& group);
    bool setReuse(bool enable);
    bool sendTo(const std::string& ip, uint16_t port, const void* data, size_t size);
    int recvFrom(std::string& ip, uint16_t& port, void* buf, size_t cap, int timeoutMs);
    uint16_t boundPort() const;
};

struct NetInterface {
    std::string name;
    std::string ip;
    std::string mask;
    std::string broadcast;
    int family = 4;        // 4 = IPv4, 6 = IPv6
    unsigned scope_id = 0; // IPv6 link scope (0 when not applicable)
    bool loopback = false;
    bool link_local = false;  // 169.254.x.x or fe80::/10 (APIPA)
};

// Enumerates usable interfaces, IPv4 first, then IPv6. Loopback and
// link-local addresses are omitted unless includeLoopback is set.
std::vector<NetInterface> localInterfaces(bool includeLoopback = false);
// Resolves a host name. IPv4 answers come first by default; IPv6 answers are
// only returned when no IPv4 address exists or preferIpv4 is false.
std::vector<std::string> resolveHost(const std::string& host, uint16_t port, bool preferIpv4 = true);
std::string localIpToward(const std::string& remoteIp, uint16_t remotePort);
// Primary outbound IPv4 address, falling back to IPv6 when the host has no
// routable IPv4 interface.
std::string primaryLocalIp();
bool isIpv4Literal(const std::string& s);
bool isIpv6Literal(const std::string& s);

bool tcpConnect(const std::string& host, uint16_t port, int timeoutMs, std::string* error);
// Opens a TCP connection to host:port honouring settings.proxy_*. Returns a
// connected socket descriptor (>0) on success, -1 on failure.
int tcpConnectViaProxy(const std::string& host, uint16_t port, const Settings& settings, int timeoutMs, std::string* error);
// Sends an HTTP/1.0 GET through the configured (or direct) path and returns the body.
bool httpGet(const std::string& url, const Settings& settings, std::string& body, std::string* error);
// HTTP/1.1 GET, JSON POST and HEAD over direct, HTTP CONNECT or SOCKS5 paths.
// HTTPS uses certificate-verified OpenSSL TLS when available at build time.
bool httpRequest(const std::string& method, const std::string& url, const std::string& requestBody, const Settings& settings, std::string& responseBody, int* status = nullptr, std::string* error = nullptr);

}  // namespace vc
