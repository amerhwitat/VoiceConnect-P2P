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
#else
    int handle = -1;
#endif
    uint16_t port = 0;

    bool open(uint16_t bindPort, std::string* error = nullptr);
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
};

std::vector<NetInterface> localInterfaces();
std::vector<std::string> resolveHost(const std::string& host, uint16_t port);
std::string localIpToward(const std::string& remoteIp, uint16_t remotePort);

bool tcpConnect(const std::string& host, uint16_t port, int timeoutMs, std::string* error);
// Opens a TCP connection to host:port honouring settings.proxy_*. Returns a
// connected socket descriptor (>0) on success, -1 on failure.
int tcpConnectViaProxy(const std::string& host, uint16_t port, const Settings& settings, int timeoutMs, std::string* error);
// Sends an HTTP/1.0 GET through the configured (or direct) path and returns the body.
bool httpGet(const std::string& url, const Settings& settings, std::string& body, std::string* error);

}  // namespace vc
