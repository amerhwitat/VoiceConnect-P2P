#include "net.h"

#include <algorithm>
#include <cstring>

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
    return handle != ~uintptr_t(0);
#else
    return handle >= 0;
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
    return true;
}

void UdpSocket::close() {
    if (valid()) {
#if defined(_WIN32)
        closeFd(handle);
        handle = ~uintptr_t(0);
#else
        closeFd(handle);
        handle = -1;
#endif
    }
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
    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(static_cast<int>(handle), &rd);
    timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    const int ready = ::select(static_cast<int>(handle) + 1, &rd, nullptr, nullptr, &tv);
    if (ready <= 0) return 0;
    sockaddr_in from{};
    socklen_type len = sizeof(from);
    const int n = static_cast<int>(::recvfrom(static_cast<int>(handle), static_cast<char*>(buf), static_cast<int>(cap), 0,
                                              reinterpret_cast<sockaddr*>(&from), &len));
    if (n < 0) return 0;
    char text[64];
    inet_ntop(AF_INET, &from.sin_addr, text, sizeof(text));
    ip = text;
    port = ntohs(from.sin_port);
    return n;
}

uint16_t UdpSocket::boundPort() const { return port; }

std::vector<NetInterface> localInterfaces() {
    std::vector<NetInterface> out;
    netInit();
#if defined(_WIN32)
    ULONG size = 15000;
    std::vector<char> buffer(size);
    auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, addrs, &size) == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    }
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, addrs, &size) != NO_ERROR) return out;
    for (auto* a = addrs; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (u->Address.lpSockaddr->sa_family != AF_INET) continue;
            auto* sa = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
            char ip[64];
            inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip));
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
            NetInterface ni;
            if (a->FriendlyName) {
                const int needed = WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, nullptr, 0, nullptr, nullptr);
                if (needed > 1) {
                    std::string name(static_cast<size_t>(needed), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, name.data(), needed, nullptr, nullptr);
                    name.resize(static_cast<size_t>(needed - 1));
                    ni.name = std::move(name);
                } else {
                    ni.name = "adapter";
                }
            } else {
                ni.name = "adapter";
            }
            ni.ip = ip;
            ni.mask = mask;
            ni.broadcast = bcast;
            if (ni.ip.rfind("169.254.", 0) == 0) continue;
            out.push_back(ni);
        }
    }
#else
    ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) != 0) return out;
    for (ifaddrs* i = ifs; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        if (!(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)) continue;
        auto* sa = reinterpret_cast<sockaddr_in*>(i->ifa_addr);
        char ip[64];
        inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip));
        if (std::strncmp(ip, "169.254.", 8) == 0) continue;
        NetInterface ni;
        ni.name = i->ifa_name ? i->ifa_name : "if";
        ni.ip = ip;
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
        out.push_back(ni);
    }
    freeifaddrs(ifs);
#endif
    return out;
}

std::vector<std::string> resolveHost(const std::string& host, uint16_t port) {
    std::vector<std::string> out;
    if (host.empty()) return out;
    in_addr direct{};
    if (inet_pton(AF_INET, host.c_str(), &direct) == 1) {
        out.push_back(host);
        return out;
    }
    (void)port;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0) return out;
    for (addrinfo* p = res; p; p = p->ai_next) {
        char ip[64];
        auto* sa = reinterpret_cast<sockaddr_in*>(p->ai_addr);
        inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip));
        if (std::find(out.begin(), out.end(), std::string(ip)) == out.end()) out.push_back(ip);
        if (out.size() >= 4) break;
    }
    freeaddrinfo(res);
    return out;
}

std::string localIpToward(const std::string& remoteIp, uint16_t remotePort) {
    UdpSocket s;
    if (!s.open(0)) return std::string();
    // connect() on UDP selects the egress interface without sending anything.
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(remotePort ? remotePort : 9);
    inet_pton(AF_INET, remoteIp.c_str(), &addr.sin_addr);
    std::string ip;
    if (::connect(static_cast<int>(s.handle), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
        sockaddr_in local{};
        socklen_type len = sizeof(local);
        getsockname(static_cast<int>(s.handle), reinterpret_cast<sockaddr*>(&local), &len);
        char text[64];
        inet_ntop(AF_INET, &local.sin_addr, text, sizeof(text));
        ip = text;
    }
    s.close();
    return ip;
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

}  // namespace vc
