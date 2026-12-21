#include "net.h"

#include <algorithm>
#include <cstring>
#include <sstream>
#include <cctype>
#if defined(VOICECONNECT_HAS_OPENSSL)
#include <openssl/ssl.h>
#include <openssl/err.h>
#endif

#include "util.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
using socklen_type = int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#if defined(__linux__)
#include <netpacket/packet.h>
#endif
using socklen_type = socklen_t;
#endif

namespace vc {
namespace {

#if defined(_WIN32)
bool wsaReady = false;
void closeFd(uintptr_t h) { closesocket(static_cast<SOCKET>(h)); }
#else
void closeFd(int h) { ::close(h); }
#endif

void setNonBlocking(intptr_t h) {
#if defined(_WIN32)
    u_long mode = 1;
    ioctlsocket(static_cast<SOCKET>(h), FIONBIO, &mode);
#else
    int flags = fcntl(static_cast<int>(h), F_GETFL, 0);
    fcntl(static_cast<int>(h), F_SETFL, flags | O_NONBLOCK);
#endif
}

void setBlocking(intptr_t h) {
#if defined(_WIN32)
    u_long mode = 0;
    ioctlsocket(static_cast<SOCKET>(h), FIONBIO, &mode);
#else
    int flags = fcntl(static_cast<int>(h), F_GETFL, 0);
    fcntl(static_cast<int>(h), F_SETFL, flags & ~O_NONBLOCK);
#endif
}

uint16_t parsePort(const std::string& s, uint16_t def) {
    try {
        int v = std::stoi(s);
        if (v <= 0 || v > 65535) return def;
        return static_cast<uint16_t>(v);
    } catch (...) {
        return def;
    }
}

}  // namespace

void netInit() {
#if defined(_WIN32)
    if (!wsaReady) {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        wsaReady = true;
    }
#endif
}

void netShutdown() {
#if defined(_WIN32)
    if (wsaReady) {
        WSACleanup();
        wsaReady = false;
    }
#endif
}

bool UdpSocket::valid() const {
#if defined(_WIN32)
    return handle != ~uintptr_t(0) || handle6 != ~uintptr_t(0);
#else
    return handle >= 0 || handle6 >= 0;
#endif
}

bool UdpSocket::dualStack() const {
#if defined(_WIN32)
    return handle6 != ~uintptr_t(0);
#else
    return handle6 >= 0;
#endif
}

bool UdpSocket::open(uint16_t bindPort, std::string* error) {
    close();
    netInit();
#if defined(_WIN32)
    SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        if (error) *error = "socket() failed";
        return false;
    }
    handle = static_cast<uintptr_t>(s);
#else
    int s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) {
        if (error) *error = "socket() failed";
        return false;
    }
    handle = s;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(bindPort);
    if (::bind(static_cast<int>(handle), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        if (error) *error = "UDP bind failed on port " + std::to_string(bindPort) + " (in use?)";
        close();
        return false;
    }
    setNonBlocking(static_cast<intptr_t>(handle));
    socklen_type len = sizeof(addr);
    getsockname(static_cast<int>(handle), reinterpret_cast<sockaddr*>(&addr), &len);
    port = ntohs(addr.sin_port);

    // Optional IPv6 companion socket bound to the same port. Failure is
    // non-fatal; IPv4 stays the default transport.
#if defined(_WIN32)
    SOCKET s6 = ::socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    if (s6 != INVALID_SOCKET) {
        int one6 = 1;
        setsockopt(s6, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one6), sizeof(one6));
        setsockopt(s6, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&one6), sizeof(one6));
        sockaddr_in6 addr6{};
        addr6.sin6_family = AF_INET6;
        addr6.sin6_addr = in6addr_any;
        addr6.sin6_port = htons(port);
        if (::bind(s6, reinterpret_cast<sockaddr*>(&addr6), sizeof(addr6)) == 0) {
            setNonBlocking(static_cast<intptr_t>(s6));
            handle6 = static_cast<uintptr_t>(s6);
        } else {
            closesocket(s6);
        }
    }
#else
    int s6 = ::socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    if (s6 >= 0) {
        int one6 = 1;
        setsockopt(s6, SOL_SOCKET, SO_REUSEADDR, &one6, sizeof(one6));
        setsockopt(s6, IPPROTO_IPV6, IPV6_V6ONLY, &one6, sizeof(one6));
        sockaddr_in6 addr6{};
        addr6.sin6_family = AF_INET6;
        addr6.sin6_addr = in6addr_any;
        addr6.sin6_port = htons(port);
        if (::bind(s6, reinterpret_cast<sockaddr*>(&addr6), sizeof(addr6)) == 0) {
            setNonBlocking(static_cast<intptr_t>(s6));
            handle6 = s6;
        } else {
            closeFd(s6);
        }
    }
#endif
    return true;
}

void UdpSocket::close() {
#if defined(_WIN32)
    if (handle != ~uintptr_t(0)) closeFd(handle);
    handle = ~uintptr_t(0);
    if (handle6 != ~uintptr_t(0)) closeFd(handle6);
    handle6 = ~uintptr_t(0);
#else
    if (handle >= 0) closeFd(handle);
    handle = -1;
    if (handle6 >= 0) closeFd(handle6);
    handle6 = -1;
#endif
    port = 0;
}

bool UdpSocket::setBroadcast(bool enable) {
    if (!valid()) return false;
    int one = enable ? 1 : 0;
    return setsockopt(static_cast<int>(handle), SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&one), sizeof(one)) == 0;
}

bool UdpSocket::setReuse(bool enable) {
    if (!valid()) return false;
    int one = enable ? 1 : 0;
    return setsockopt(static_cast<int>(handle), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof(one)) == 0;
}

bool UdpSocket::joinMulticast(const std::string& group) {
    if (!valid()) return false;
    ip_mreq req{};
    req.imr_multiaddr.s_addr = inet_addr(group.c_str());
    req.imr_interface.s_addr = htonl(INADDR_ANY);
    return setsockopt(static_cast<int>(handle), IPPROTO_IP, IP_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&req), sizeof(req)) == 0;
}

bool UdpSocket::sendTo(const std::string& ip, uint16_t destPort, const void* data, size_t size) {
    if (!valid() || ip.empty() || destPort == 0) return false;
    if (isIpv6Literal(ip)) {
        if (handle6 < 0) return false;
        sockaddr_in6 addr{};
        addr.sin6_family = AF_INET6;
        addr.sin6_port = htons(destPort);
        if (inet_pton(AF_INET6, ip.c_str(), &addr.sin6_addr) != 1) return false;
        const int sent = static_cast<int>(::sendto(static_cast<int>(handle6), static_cast<const char*>(data),
                                                   static_cast<int>(size), 0, reinterpret_cast<sockaddr*>(&addr),
                                                   sizeof(addr)));
        return sent == static_cast<int>(size);
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(destPort);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) return false;
    const int sent = static_cast<int>(::sendto(static_cast<int>(handle), static_cast<const char*>(data), static_cast<int>(size), 0,
                                               reinterpret_cast<sockaddr*>(&addr), sizeof(addr)));
    return sent == static_cast<int>(size);
}

int UdpSocket::recvFrom(std::string& ip, uint16_t& port, void* buf, size_t cap, int timeoutMs) {
    if (!valid()) return -1;
#if defined(_WIN32)
    const SOCKET fd4 = handle != ~uintptr_t(0) ? static_cast<SOCKET>(handle) : INVALID_SOCKET;
    const SOCKET fd6 = handle6 != ~uintptr_t(0) ? static_cast<SOCKET>(handle6) : INVALID_SOCKET;
    const bool has4 = fd4 != INVALID_SOCKET;
    const bool has6 = fd6 != INVALID_SOCKET;
#else
    const int fd4 = handle;
    const int fd6 = handle6;
    const bool has4 = fd4 >= 0;
    const bool has6 = fd6 >= 0;
#endif
    fd_set rd;
    FD_ZERO(&rd);
    if (has4) FD_SET(fd4, &rd);
    if (has6) FD_SET(fd6, &rd);
    if (!has4 && !has6) return -1;
    timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
#if defined(_WIN32)
    const int ready = ::select(0, &rd, nullptr, nullptr, &tv);
#else
    const int ready = ::select(std::max(fd4, fd6) + 1, &rd, nullptr, nullptr, &tv);
#endif
    if (ready <= 0) return 0;
    if (has6 && FD_ISSET(fd6, &rd)) {
        sockaddr_in6 from{};
        socklen_type len = sizeof(from);
        const int n = static_cast<int>(::recvfrom(fd6, static_cast<char*>(buf), static_cast<int>(cap), 0,
                                                  reinterpret_cast<sockaddr*>(&from), &len));
        if (n < 0) return 0;
        char text[INET6_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET6, &from.sin6_addr, text, sizeof(text));
        ip = text;
        port = ntohs(from.sin6_port);
        return n;
    }
    sockaddr_in from{};
    socklen_type len = sizeof(from);
    const int n = static_cast<int>(::recvfrom(fd4, static_cast<char*>(buf), static_cast<int>(cap), 0,
                                              reinterpret_cast<sockaddr*>(&from), &len));
    if (n < 0) return 0;
    char text[64];
    inet_ntop(AF_INET, &from.sin_addr, text, sizeof(text));
    ip = text;
    port = ntohs(from.sin_port);
    return n;
}

uint16_t UdpSocket::boundPort() const { return port; }

namespace {

std::string formatIpv6(const in6_addr& addr) {
    char text[INET6_ADDRSTRLEN] = {0};
    if (!inet_ntop(AF_INET6, &addr, text, sizeof(text))) return std::string();
    return std::string(text);
}

std::string ipv6MaskPrefix(const in6_addr& mask) {
    int bits = 0;
    for (unsigned char c : mask.s6_addr) {
        if (c == 0xFF) { bits += 8; continue; }
        for (int i = 7; i >= 0; --i) {
            if (c & (1 << i)) ++bits;
            else return std::to_string(bits);
        }
    }
    return std::to_string(bits);
}

bool usableIpv6(const in6_addr& addr) {
    if (IN6_IS_ADDR_LOOPBACK(&addr)) return false;
    if (IN6_IS_ADDR_LINKLOCAL(&addr)) return false;
    if (IN6_IS_ADDR_MULTICAST(&addr)) return false;
    if (IN6_IS_ADDR_UNSPECIFIED(&addr)) return false;
    return true;
}

void sortIpv4First(std::vector<NetInterface>& list) {
    std::stable_sort(list.begin(), list.end(), [](const NetInterface& a, const NetInterface& b) {
        if (a.link_local != b.link_local) return !a.link_local;  // routable first
        if (a.family != b.family) return a.family < b.family;  // 4 before 6
        const bool aPrivate = a.ip.rfind("10.", 0) == 0 || a.ip.rfind("192.168.", 0) == 0 || a.ip.rfind("172.", 0) == 0;
        const bool bPrivate = b.ip.rfind("10.", 0) == 0 || b.ip.rfind("192.168.", 0) == 0 || b.ip.rfind("172.", 0) == 0;
        if (aPrivate != bPrivate) return aPrivate;  // physical LAN first
        return a.name < b.name;
    });
}

}  // namespace

std::vector<NetInterface> localInterfaces(bool includeLoopback) {
    std::vector<NetInterface> out;
    netInit();
#if defined(_WIN32)
    ULONG size = 15000;
    std::vector<char> buffer(size);
    auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    ULONG flags = GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, addrs, &size);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        rc = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, addrs, &size);
    }
    if (rc != NO_ERROR) return out;
    for (auto* a = addrs; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        const bool loopbackAdapter = a->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const int family = u->Address.lpSockaddr->sa_family;
            if (family != AF_INET && family != AF_INET6) continue;
            NetInterface ni;
            ni.name = "adapter";
            if (a->FriendlyName) {
                const int needed = WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, nullptr, 0, nullptr, nullptr);
                if (needed > 1) {
                    std::string name(static_cast<size_t>(needed), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, name.data(), needed, nullptr, nullptr);
                    name.resize(static_cast<size_t>(needed - 1));
                    ni.name = std::move(name);
                }
            }
            if (family == AF_INET) {
                auto* sa = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
                char ip[64];
                inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip));
                ni.link_local = std::strncmp(ip, "169.254.", 8) == 0;
                const unsigned long prefix = u->OnLinkPrefixLength;
                const unsigned long maskBits = prefix ? (0xFFFFFFFFul << (32 - prefix)) & 0xFFFFFFFFul : 0xFFFFFF00ul;
                in_addr m{};
                m.s_addr = htonl(static_cast<uint32_t>(maskBits));
                char mask[64];
                inet_ntop(AF_INET, &m, mask, sizeof(mask));
                in_addr b{};
                b.s_addr = sa->sin_addr.s_addr | ~m.s_addr;
                char bcast[64];
                inet_ntop(AF_INET, &b, bcast, sizeof(bcast));
                ni.ip = ip;
                ni.mask = mask;
                ni.broadcast = bcast;
                ni.family = 4;
            } else {
                auto* sa6 = reinterpret_cast<sockaddr_in6*>(u->Address.lpSockaddr);
                if (IN6_IS_ADDR_LOOPBACK(&sa6->sin6_addr) || IN6_IS_ADDR_MULTICAST(&sa6->sin6_addr) ||
                    IN6_IS_ADDR_UNSPECIFIED(&sa6->sin6_addr))
                    continue;
                ni.link_local = IN6_IS_ADDR_LINKLOCAL(&sa6->sin6_addr);
                ni.ip = formatIpv6(sa6->sin6_addr);
                ni.mask = "/" + std::to_string(u->OnLinkPrefixLength);
                ni.family = 6;
                ni.scope_id = sa6->sin6_scope_id;
            }
            ni.loopback = loopbackAdapter;
            if (ni.loopback && !includeLoopback) continue;
            out.push_back(std::move(ni));
        }
    }
#else
    ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) != 0) return out;
    for (ifaddrs* i = ifs; i; i = i->ifa_next) {
        if (!i->ifa_addr) continue;
        const int family = i->ifa_addr->sa_family;
        if (family != AF_INET && family != AF_INET6) continue;
        const bool loopback = (i->ifa_flags & IFF_LOOPBACK) != 0;
        if (!(i->ifa_flags & IFF_UP)) continue;
        if (loopback && !includeLoopback) continue;
        NetInterface ni;
        ni.name = i->ifa_name ? i->ifa_name : "if";
        ni.loopback = loopback;
        if (family == AF_INET) {
            auto* sa = reinterpret_cast<sockaddr_in*>(i->ifa_addr);
            char ip[64];
            inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip));
            ni.link_local = std::strncmp(ip, "169.254.", 8) == 0;
            ni.ip = ip;
            ni.family = 4;
            if (i->ifa_netmask) {
                auto* nm = reinterpret_cast<sockaddr_in*>(i->ifa_netmask);
                char mask[64];
                inet_ntop(AF_INET, &nm->sin_addr, mask, sizeof(mask));
                ni.mask = mask;
                in_addr b{};
                b.s_addr = sa->sin_addr.s_addr | ~nm->sin_addr.s_addr;
                char bcast[64];
                inet_ntop(AF_INET, &b, bcast, sizeof(bcast));
                ni.broadcast = bcast;
            }
            if (ni.broadcast.empty()) {
                auto dot = ni.ip.find_last_of('.');
                if (dot != std::string::npos) ni.broadcast = ni.ip.substr(0, dot + 1) + "255";
            }
        } else {
            auto* sa6 = reinterpret_cast<sockaddr_in6*>(i->ifa_addr);
            if (IN6_IS_ADDR_LOOPBACK(&sa6->sin6_addr) || IN6_IS_ADDR_MULTICAST(&sa6->sin6_addr) ||
                IN6_IS_ADDR_UNSPECIFIED(&sa6->sin6_addr))
                continue;
            ni.link_local = IN6_IS_ADDR_LINKLOCAL(&sa6->sin6_addr);
            ni.ip = formatIpv6(sa6->sin6_addr);
            ni.family = 6;
            ni.scope_id = sa6->sin6_scope_id;
            if (i->ifa_netmask) {
                auto* nm6 = reinterpret_cast<sockaddr_in6*>(i->ifa_netmask);
                ni.mask = "/" + ipv6MaskPrefix(nm6->sin6_addr);
            }
        }
        out.push_back(std::move(ni));
    }
    freeifaddrs(ifs);
#endif
    sortIpv4First(out);
    return out;
}

bool isIpv4Literal(const std::string& s) {
    in_addr a{};
    return inet_pton(AF_INET, s.c_str(), &a) == 1;
}

bool isIpv6Literal(const std::string& s) {
    in6_addr a{};
    return inet_pton(AF_INET6, s.c_str(), &a) == 1;
}

std::vector<std::string> resolveHost(const std::string& host, uint16_t port, bool preferIpv4) {
    std::vector<std::string> v4, v6;
    if (host.empty()) return v4;
    if (isIpv4Literal(host)) {
        v4.push_back(host);
        return v4;
    }
    if (isIpv6Literal(host)) {
        v6.push_back(host);
        return v6;
    }
    // getaddrinfo() on Windows requires Winsock initialization even when
    // the caller has not created a socket yet (for example, resolving
    // "localhost" during startup or candidate gathering).
    netInit();
    (void)port;
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0) return v4;
    for (addrinfo* p = res; p; p = p->ai_next) {
        char ip[INET6_ADDRSTRLEN] = {0};
        if (p->ai_family == AF_INET) {
            auto* sa = reinterpret_cast<sockaddr_in*>(p->ai_addr);
            inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip));
            if (std::find(v4.begin(), v4.end(), std::string(ip)) == v4.end()) v4.push_back(ip);
        } else if (p->ai_family == AF_INET6) {
            auto* sa = reinterpret_cast<sockaddr_in6*>(p->ai_addr);
            if (!usableIpv6(sa->sin6_addr)) continue;
            inet_ntop(AF_INET6, &sa->sin6_addr, ip, sizeof(ip));
            if (std::find(v6.begin(), v6.end(), std::string(ip)) == v6.end()) v6.push_back(ip);
        }
        if (v4.size() + v6.size() >= 8) break;
    }
    freeaddrinfo(res);
    if (preferIpv4 && !v4.empty()) return v4;  // IPv4 is authoritative by policy
    std::vector<std::string> out;
    out.reserve(v4.size() + v6.size());
    out.insert(out.end(), v4.begin(), v4.end());
    out.insert(out.end(), v6.begin(), v6.end());
    return out;
}

std::string localIpToward(const std::string& remoteIp, uint16_t remotePort) {
    if (remoteIp.empty()) return std::string();
    const bool v6 = isIpv6Literal(remoteIp);
    const int family = v6 ? AF_INET6 : AF_INET;
    int fd = static_cast<int>(::socket(family, SOCK_DGRAM, IPPROTO_UDP));
    if (fd < 0) return std::string();
    std::string ip;
    if (v6) {
        sockaddr_in6 addr{};
        addr.sin6_family = AF_INET6;
        addr.sin6_port = htons(remotePort ? remotePort : 9);
        inet_pton(AF_INET6, remoteIp.c_str(), &addr.sin6_addr);
        if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            sockaddr_in6 local{};
            socklen_type len = sizeof(local);
            if (getsockname(fd, reinterpret_cast<sockaddr*>(&local), &len) == 0) ip = formatIpv6(local.sin6_addr);
        }
    } else {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(remotePort ? remotePort : 9);
        inet_pton(AF_INET, remoteIp.c_str(), &addr.sin_addr);
        if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            sockaddr_in local{};
            socklen_type len = sizeof(local);
            if (getsockname(fd, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
                char text[64];
                inet_ntop(AF_INET, &local.sin_addr, text, sizeof(text));
                ip = text;
            }
        }
    }
    closeFd(static_cast<intptr_t>(fd));
    return ip;
}

std::string primaryLocalIp() {
    std::string ip = localIpToward("1.1.1.1", 53);
    if (!ip.empty() && !isIpv6Literal(ip)) return ip;
    for (const auto& ni : localInterfaces()) {
        if (ni.family == 4) return ni.ip;
    }
    const std::string v6 = localIpToward("2606:4700:4700::1111", 53);
    if (!v6.empty()) return v6;
    for (const auto& ni : localInterfaces()) return ni.ip;
    return "127.0.0.1";
}

namespace {

int connectWithTimeout(const std::string& ip, uint16_t port, int timeoutMs, std::string* error) {
    int fd = static_cast<int>(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (fd < 0) {
        if (error) *error = "socket() failed";
        return -1;
    }
    setNonBlocking(fd);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        if (error) *error = "invalid address " + ip;
        closeFd(fd);
        return -1;
    }
    const int rc = ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (rc != 0) {
        fd_set wr, ex;
        FD_ZERO(&wr);
        FD_ZERO(&ex);
        FD_SET(fd, &wr);
        FD_SET(fd, &ex);
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        const int ready = ::select(fd + 1, nullptr, &wr, &ex, &tv);
        if (ready <= 0 || FD_ISSET(fd, &ex)) {
            if (error) *error = "connect timed out";
            closeFd(fd);
            return -1;
        }
        int soErr = 0;
        socklen_type len = sizeof(soErr);
        getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &len);
        if (soErr != 0) {
            if (error) *error = "connect refused";
            closeFd(fd);
            return -1;
        }
    }
    setBlocking(fd);
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
    return fd;
}

bool sendAll(int fd, const std::string& data) {
    size_t off = 0;
    while (off < data.size()) {
        const int n = static_cast<int>(::send(fd, data.data() + off, static_cast<int>(data.size() - off), 0));
        if (n <= 0) return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

bool recvExact(int fd, char* out, size_t n) {
    size_t off = 0;
    while (off < n) {
        const int r = static_cast<int>(::recv(fd, out + off, static_cast<int>(n - off), 0));
        if (r <= 0) return false;
        off += static_cast<size_t>(r);
    }
    return true;
}

// Reads until the HTTP header terminator; returns bytes consumed of body in `rest`.
bool readHttpHeader(int fd, std::string& header, std::string& rest) {
    header.clear();
    rest.clear();
    char c;
    while (header.size() < 32768) {
        if (!recvExact(fd, &c, 1)) return false;
        header.push_back(c);
        if (header.size() >= 4 && header.compare(header.size() - 4, 4, "\r\n\r\n") == 0) return true;
    }
    return false;
}

}  // namespace

bool tcpConnect(const std::string& host, uint16_t port, int timeoutMs, std::string* error) {
    netInit();
    auto ips = resolveHost(host, port);
    if (ips.empty()) {
        if (error) *error = "cannot resolve " + host;
        return false;
    }
    int fd = connectWithTimeout(ips.front(), port, timeoutMs, error);
    if (fd < 0) return false;
    closeFd(fd);
    return true;
}

int tcpConnectViaProxy(const std::string& host, uint16_t port, const Settings& settings, int timeoutMs, std::string* error) {
    netInit();
    if (settings.proxy_type == "none" || settings.proxy_host.empty()) {
        auto ips = resolveHost(host, port);
        if (ips.empty()) {
            if (error) *error = "cannot resolve " + host;
            return -1;
        }
        return connectWithTimeout(ips.front(), port, timeoutMs, error);
    }
    auto proxyIps = resolveHost(settings.proxy_host, settings.proxy_port);
    if (proxyIps.empty()) {
        if (error) *error = "cannot resolve proxy " + settings.proxy_host;
        return -1;
    }
    int fd = connectWithTimeout(proxyIps.front(), settings.proxy_port, timeoutMs, error);
    if (fd < 0) return -1;

    if (settings.proxy_type == "http") {
        std::string req = "CONNECT " + host + ":" + std::to_string(port) + " HTTP/1.1\r\nHost: " + host + ":" +
                          std::to_string(port) + "\r\n";
        if (!settings.proxy_user.empty()) {
            std::string token = base64Encode(std::vector<uint8_t>(settings.proxy_user.begin(), settings.proxy_user.end()));
            std::string raw = settings.proxy_user + ":" + settings.proxy_pass;
            token = base64Encode(std::vector<uint8_t>(raw.begin(), raw.end()));
            req += "Proxy-Authorization: Basic " + token + "\r\n";
        }
        req += "Proxy-Connection: keep-alive\r\n\r\n";
        if (!sendAll(fd, req)) {
            if (error) *error = "proxy write failed";
            closeFd(fd);
            return -1;
        }
        std::string header, rest;
        if (!readHttpHeader(fd, header, rest)) {
            if (error) *error = "no proxy response";
            closeFd(fd);
            return -1;
        }
        if (header.find(" 200") == std::string::npos) {
            if (error) *error = "proxy refused: " + header.substr(0, std::min<size_t>(header.size(), 64));
            closeFd(fd);
            return -1;
        }
        return fd;
    }

    if (settings.proxy_type == "socks5") {
        const bool auth = !settings.proxy_user.empty();
        std::string greet;
        greet.push_back(static_cast<char>(0x05));
        greet.push_back(static_cast<char>(auth ? 2 : 1));
        greet.push_back(static_cast<char>(0x00));
        if (auth) greet.push_back(static_cast<char>(0x02));
        if (!sendAll(fd, greet)) {
            closeFd(fd);
            if (error) *error = "socks write failed";
            return -1;
        }
        char sel[2];
        if (!recvExact(fd, sel, 2) || sel[0] != 5) {
            closeFd(fd);
            if (error) *error = "bad socks reply";
            return -1;
        }
        if (static_cast<unsigned char>(sel[1]) == 0x02) {
            std::string a;
            a.push_back(1);
            a.push_back(static_cast<char>(settings.proxy_user.size()));
            a += settings.proxy_user;
            a.push_back(static_cast<char>(settings.proxy_pass.size()));
            a += settings.proxy_pass;
            if (!sendAll(fd, a)) {
                closeFd(fd);
                if (error) *error = "socks auth failed";
                return -1;
            }
            char ok[2];
            if (!recvExact(fd, ok, 2) || ok[1] != 0) {
                closeFd(fd);
                if (error) *error = "socks auth rejected";
                return -1;
            }
        } else if (static_cast<unsigned char>(sel[1]) == 0xFF) {
            closeFd(fd);
            if (error) *error = "socks: no acceptable auth";
            return -1;
        }
        std::string req;
        req.push_back(0x05);
        req.push_back(0x01);
        req.push_back(0x00);
        req.push_back(0x03);
        req.push_back(static_cast<char>(host.size()));
        req += host;
        req.push_back(static_cast<char>((port >> 8) & 0xFF));
        req.push_back(static_cast<char>(port & 0xFF));
        if (!sendAll(fd, req)) {
            closeFd(fd);
            if (error) *error = "socks connect failed";
            return -1;
        }
        char head[4];
        if (!recvExact(fd, head, 4) || head[1] != 0) {
            closeFd(fd);
            if (error) *error = "socks connect rejected";
            return -1;
        }
        size_t addrLen = 0;
        if (head[3] == 0x01) addrLen = 4;
        else if (head[3] == 0x04) addrLen = 16;
        else if (head[3] == 0x03) {
            char l;
            if (!recvExact(fd, &l, 1)) {
                closeFd(fd);
                return -1;
            }
            addrLen = static_cast<size_t>(static_cast<unsigned char>(l));
        } else {
            closeFd(fd);
            return -1;
        }
        std::vector<char> skip(addrLen + 2);
        if (!recvExact(fd, skip.data(), skip.size())) {
            closeFd(fd);
            return -1;
        }
        return fd;
    }

    if (error) *error = "unknown proxy type";
    closeFd(fd);
    return -1;
}

bool httpGet(const std::string& url, const Settings& settings, std::string& body, std::string* error) {
    std::string rest = url;
    bool tls = false;
    if (rest.rfind("https://", 0) == 0) {
        rest = rest.substr(8);
        tls = true;
    } else if (rest.rfind("http://", 0) == 0) {
        rest = rest.substr(7);
    }
    const auto slash = rest.find('/');
    std::string hostPort = slash == std::string::npos ? rest : rest.substr(0, slash);
    std::string path = slash == std::string::npos ? "/" : rest.substr(slash);
    std::string host = hostPort;
    uint16_t port = tls ? 443 : 80;
    const auto colon = hostPort.find(':');
    if (colon != std::string::npos) {
        host = hostPort.substr(0, colon);
        port = parsePort(hostPort.substr(colon + 1), port);
    }
    if (tls) {
        if (error) *error = "https requires TLS support (not compiled in)";
        return false;
    }
    int fd = tcpConnectViaProxy(host, port, settings, 5000, error);
    if (fd < 0) return false;
    std::string req = "GET " + path + " HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: VoiceConnect/1.1\r\nAccept: application/json\r\n\r\n";
    if (!sendAll(fd, req)) {
        closeFd(fd);
        if (error) *error = "write failed";
        return false;
    }
    std::string header, buffered;
    if (!readHttpHeader(fd, header, buffered)) {
        closeFd(fd);
        if (error) *error = "no response";
        return false;
    }
    body = buffered;
    char buf[4096];
    while (true) {
        const int n = static_cast<int>(::recv(fd, buf, sizeof(buf), 0));
        if (n <= 0) break;
        body.append(buf, static_cast<size_t>(n));
        if (body.size() > 4 * 1024 * 1024) break;
    }
    closeFd(fd);
    if (header.find(" 200") == std::string::npos && header.find(" 2") == std::string::npos) {
        if (error) *error = "HTTP status: " + header.substr(0, std::min<size_t>(header.size(), 48));
        return false;
    }
    return true;
}


bool httpRequest(const std::string& method, const std::string& url, const std::string& requestBody,
                 const Settings& settings, std::string& responseBody, int* status, std::string* error) {
    std::string verb = method;
    std::transform(verb.begin(), verb.end(), verb.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (verb != "GET" && verb != "POST" && verb != "HEAD") { if (error) *error = "only GET, POST and HEAD are supported"; return false; }
    const bool tls = url.rfind("https://", 0) == 0, plain = url.rfind("http://", 0) == 0;
    if (!tls && !plain) { if (error) *error = "URL must use http:// or https://"; return false; }
#if !defined(VOICECONNECT_HAS_OPENSSL)
    if (tls) { if (error) *error = "HTTPS unavailable: build with OpenSSL TLS support"; return false; }
#endif
    std::string rest = url.substr(tls ? 8 : 7);
    const size_t slash = rest.find_first_of("/?#");
    const std::string authority = slash == std::string::npos ? rest : rest.substr(0, slash);
    std::string path = slash == std::string::npos ? "/" : rest.substr(slash);
    if (!path.empty() && (path.front() == '?' || path.front() == '#')) path = "/" + path;
    std::string host = authority; uint16_t port = tls ? 443 : 80;
    if (!authority.empty() && authority.front() == '[') {
        const size_t close = authority.find(']');
        if (close == std::string::npos) { if (error) *error = "invalid IPv6 URL authority"; return false; }
        host = authority.substr(1, close - 1);
        if (close + 1 < authority.size() && authority[close + 1] == ':') port = parsePort(authority.substr(close + 2), port);
    } else {
        const size_t colon = authority.find_last_of(':');
        if (colon != std::string::npos) { host = authority.substr(0, colon); port = parsePort(authority.substr(colon + 1), port); }
    }
    if (host.empty()) { if (error) *error = "URL host is empty"; return false; }
    const bool forwardHttpProxy = !tls && settings.proxy_type == "http" && !settings.proxy_host.empty();
    int fd = -1;
    if (forwardHttpProxy) {
        const auto proxyIps = resolveHost(settings.proxy_host, settings.proxy_port);
        if (proxyIps.empty()) { if (error) *error = "cannot resolve HTTP proxy"; return false; }
        fd = connectWithTimeout(proxyIps.front(), settings.proxy_port, 7000, error);
    } else {
        fd = tcpConnectViaProxy(host, port, settings, 7000, error);
    }
    if (fd < 0) return false;
#if defined(VOICECONNECT_HAS_OPENSSL)
    SSL_CTX* ctx = nullptr; SSL* ssl = nullptr;
    if (tls) {
        ctx = SSL_CTX_new(TLS_client_method());
        if (!ctx) { closeFd(fd); if (error) *error = "TLS context creation failed"; return false; }
        SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr); SSL_CTX_set_default_verify_paths(ctx);
        ssl = SSL_new(ctx);
        if (!ssl) { SSL_CTX_free(ctx); closeFd(fd); if (error) *error = "TLS session creation failed"; return false; }
        SSL_set_tlsext_host_name(ssl, host.c_str()); SSL_set1_host(ssl, host.c_str()); SSL_set_fd(ssl, fd);
        if (SSL_connect(ssl) != 1) { if (error) *error = "TLS handshake/certificate verification failed"; SSL_free(ssl); SSL_CTX_free(ctx); closeFd(fd); return false; }
    }
#endif
    auto writeBytes = [&](const char* data, size_t size) -> bool {
#if defined(VOICECONNECT_HAS_OPENSSL)
        if (ssl) { size_t off=0; while(off<size){int n=SSL_write(ssl,data+off,static_cast<int>(std::min<size_t>(size-off,1u<<20)));if(n<=0)return false;off+=static_cast<size_t>(n);}return true; }
#endif
        return sendAll(fd, std::string(data,size));
    };
    auto readBytes = [&](char* out, size_t cap) -> int {
#if defined(VOICECONNECT_HAS_OPENSSL)
        if (ssl) return SSL_read(ssl,out,static_cast<int>(std::min<size_t>(cap,1u<<20)));
#endif
        return static_cast<int>(::recv(fd,out,static_cast<int>(cap),0));
    };
    const std::string requestTarget = forwardHttpProxy ? url : path;
    std::string req=verb+" "+requestTarget+" HTTP/1.1\r\nHost: "+host+"\r\nUser-Agent: VoiceConnect/1.2\r\nAccept: application/json\r\nConnection: close\r\n";
    if (forwardHttpProxy && !settings.proxy_user.empty()) {
        const std::string raw = settings.proxy_user + ":" + settings.proxy_pass;
        req += "Proxy-Authorization: Basic " + base64Encode(std::vector<uint8_t>(raw.begin(), raw.end())) + "\r\n";
    }
    if(verb=="POST")req+="Content-Type: application/json\r\nContent-Length: "+std::to_string(requestBody.size())+"\r\n";
    req+="\r\n"; if(verb=="POST")req+=requestBody;
    auto cleanup=[&](){
#if defined(VOICECONNECT_HAS_OPENSSL)
        if(ssl){SSL_shutdown(ssl);SSL_free(ssl);} if(ctx)SSL_CTX_free(ctx);
#endif
        closeFd(fd);
    };
    if(!writeBytes(req.data(),req.size())){if(error)*error="HTTP request write failed";cleanup();return false;}
    std::string header; char buf[4096];
    while(header.size()<32768){
        int n=readBytes(buf,1);if(n<=0)break;header.push_back(buf[0]);
        if(header.size()>=4&&header.compare(header.size()-4,4,"\r\n\r\n")==0)break;
    }
    if(header.size()<4||header.compare(header.size()-4,4,"\r\n\r\n")!=0){if(error)*error="incomplete HTTP response headers";cleanup();return false;}
    int code=0;{std::istringstream line(header);std::string version;line>>version>>code;} if(status)*status=code;
    responseBody.clear();
    if(verb!="HEAD")while(responseBody.size()<4*1024*1024){int n=readBytes(buf,sizeof(buf));if(n<=0)break;responseBody.append(buf,static_cast<size_t>(n));}
    cleanup();
    if(code<200||code>=300){if(error)*error="HTTP status "+std::to_string(code);return false;}
    return true;
}

}  // namespace vc
