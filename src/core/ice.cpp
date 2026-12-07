#include "ice.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <set>

#include "util.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socklen_type = int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using socklen_type = socklen_t;
#endif

namespace vc {
namespace {

constexpr uint16_t kBindingRequest = 0x0001;
constexpr uint16_t kBindingSuccess = 0x0101;
constexpr uint32_t kMagicCookie = 0x2112A442u;
constexpr uint16_t kAttrMappedAddress = 0x0001;
constexpr uint16_t kAttrXorMappedAddress = 0x0020;
constexpr uint16_t kAttrErrorCode = 0x0009;

void put16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[1] = static_cast<uint8_t>(v & 0xFF);
}

uint16_t get16(const uint8_t* p) { return static_cast<uint16_t>((p[0] << 8) | p[1]); }

uint32_t get32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

#if defined(_WIN32)
using native_socket = SOCKET;
constexpr native_socket kInvalid = INVALID_SOCKET;
void closeSocket(native_socket s) { closesocket(s); }
#else
using native_socket = int;
constexpr native_socket kInvalid = -1;
void closeSocket(native_socket s) { ::close(s); }
#endif

void setNonBlocking(native_socket s) {
#if defined(_WIN32)
    u_long mode = 1;
    ioctlsocket(s, FIONBIO, &mode);
#else
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif
}

struct Tx {
    uint8_t id[12];
    size_t server_index = 0;
    uint64_t last_send_ms = 0;
};

std::string formatV4(const in_addr& a) {
    char buf[INET_ADDRSTRLEN] = {0};
    inet_ntop(AF_INET, &a, buf, sizeof(buf));
    return std::string(buf);
}

std::string formatV6(const in6_addr& a) {
    char buf[INET6_ADDRSTRLEN] = {0};
    inet_ntop(AF_INET6, &a, buf, sizeof(buf));
    return std::string(buf);
}

bool sendBinding(native_socket s, const sockaddr_storage& to, const std::vector<uint8_t>& pkt) {
    const auto* sa = reinterpret_cast<const sockaddr*>(&to);
    const int len = to.ss_family == AF_INET6 ? static_cast<int>(sizeof(sockaddr_in6)) : static_cast<int>(sizeof(sockaddr_in));
    return ::sendto(s, reinterpret_cast<const char*>(pkt.data()), static_cast<int>(pkt.size()), 0, sa, len) ==
           static_cast<int>(pkt.size());
}

}  // namespace

const char* IceCandidate::typeName() const {
    switch (type) {
        case IceCandidateType::Host: return "host";
        case IceCandidateType::ServerReflexive: return "srflx";
        case IceCandidateType::PeerReflexive: return "prflx";
        case IceCandidateType::Relay: return "relay";
    }
    return "host";
}

std::string IceCandidate::toString() const {
    return std::string(typeName()) + " " + address + ":" + std::to_string(port) + " prio=" +
           std::to_string(priority) + (ipv6 ? " ipv6" : "");
}

const char* IceStatus::stateName() const {
    switch (state) {
        case IceState::Idle: return "Idle";
        case IceState::Gathering: return "Gathering";
        case IceState::Ready: return "Ready";
        case IceState::Degraded: return "Degraded";
        case IceState::Failed: return "Failed";
    }
    return "Unknown";
}

bool IceAgent::splitServerSpec(const std::string& spec, std::string& host, uint16_t& port) {
    std::string s = trim(spec);
    if (s.empty()) return false;
    if (startsWith(s, "stun:")) s = s.substr(5);
    else if (startsWith(s, "turn:")) s = s.substr(5);
    else if (startsWith(s, "stuns:")) s = s.substr(6);
    else if (startsWith(s, "turns:")) s = s.substr(6);

    // URI-style server specifications may contain exactly the "//" after
    // the scheme. Reject a lone slash instead of silently dropping hostname
    // characters.
    if (startsWith(s, "//")) s = s.substr(2);
    else if (startsWith(s, "/")) return false;

    port = 3478;
    host = s;
    const auto parsePort = [](const std::string& value, uint16_t& parsed) {
        if (value.empty()) return false;
        uint32_t number = 0;
        for (const char ch : value) {
            if (ch < '0' || ch > '9') return false;
            const uint32_t digit = static_cast<uint32_t>(ch - '0');
            if (number > (65535u - digit) / 10u) return false;
            number = number * 10u + digit;
        }
        if (number == 0) return false;
        parsed = static_cast<uint16_t>(number);
        return true;
    };

    if (!s.empty() && s.front() == '[') {  // [2001:db8::1]:3478
        const auto close = s.find(']');
        if (close == std::string::npos || close == 1) return false;
        host = s.substr(1, close - 1);
        const std::string suffix = s.substr(close + 1);
        if (!suffix.empty()) {
            if (suffix.front() != ':' || !parsePort(suffix.substr(1), port)) return false;
        }
        return !host.empty();
    }

    const auto first = s.find(':');
    const auto last = s.find_last_of(':');
    if (first != std::string::npos && first == last) {  // hostname:port
        host = s.substr(0, first);
        if (!parsePort(s.substr(first + 1), port)) return false;
    }
    return !host.empty() && port != 0;
}

std::vector<uint8_t> IceAgent::buildBindingRequest(const uint8_t transaction[12]) {
    std::vector<uint8_t> pkt(20, 0);
    put16(pkt.data(), kBindingRequest);
    put16(pkt.data() + 2, 0);  // no attributes
    pkt[4] = 0x21;
    pkt[5] = 0x12;
    pkt[6] = 0xA4;
    pkt[7] = 0x42;
    std::memcpy(pkt.data() + 8, transaction, 12);
    return pkt;
}

bool IceAgent::parseBindingResponse(const uint8_t* data, size_t size, const uint8_t transaction[12],
                                    std::string& ip, uint16_t& port, std::string* error) {
    if (!data || size < 20) {
        if (error) *error = "short STUN message";
        return false;
    }
    const uint16_t type = get16(data);
    if ((type & 0xC000u) != 0u) {
        if (error) *error = "invalid STUN message type bits";
        return false;
    }
    if (type == 0x0111) {  // binding error
        if (error) *error = "STUN server returned an error";
        return false;
    }
    if (type != kBindingSuccess) {
        if (error) *error = "not a binding success (" + std::to_string(type) + ")";
        return false;
    }
    if (get32(data + 4) != kMagicCookie) {
        if (error) *error = "bad magic cookie";
        return false;
    }
    if (transaction && std::memcmp(data + 8, transaction, 12) != 0) {
        if (error) *error = "transaction id mismatch";
        return false;
    }
    const size_t declared = get16(data + 2);
    if ((declared & 3u) != 0u || declared != size - 20u) {
        if (error) *error = "STUN message length does not match datagram";
        return false;
    }
    const size_t limit = 20u + declared;
    size_t off = 20;
    bool found = false;
    std::string err_reason;
    while (off < limit) {
        if (limit - off < 4u) {
            if (error) *error = "truncated STUN attribute header";
            return false;
        }
        const uint16_t attr = get16(data + off);
        const uint16_t len = get16(data + off + 2);
        const size_t value = off + 4u;
        const size_t padded_len = (static_cast<size_t>(len) + 3u) & ~size_t(3u);
        if (padded_len > limit - value) {
            if (error) *error = "STUN attribute exceeds message boundary";
            return false;
        }
        if (attr == kAttrXorMappedAddress || attr == kAttrMappedAddress) {
            if (len < 4u || data[value] != 0u) {
                if (error) *error = "malformed mapped-address attribute";
                return false;
            }
            const uint8_t family = data[value + 1];
            const bool xor_address = attr == kAttrXorMappedAddress;
            if ((family == 0x01u && len != 8u) || (family == 0x02u && len != 20u) ||
                (family != 0x01u && family != 0x02u)) {
                if (error) *error = "invalid mapped-address family or length";
                return false;
            }
            uint16_t mapped_port = get16(data + value + 2u);
            if (xor_address) mapped_port ^= static_cast<uint16_t>(kMagicCookie >> 16);
            if (family == 0x01u) {
                uint8_t address[4];
                for (int i = 0; i < 4; ++i) {
                    const uint8_t mask = xor_address
                        ? static_cast<uint8_t>(kMagicCookie >> (24 - 8 * i)) : 0u;
                    address[i] = static_cast<uint8_t>(data[value + 4u + i] ^ mask);
                }
                in_addr parsed{};
                std::memcpy(&parsed, address, sizeof(address));
                ip = formatV4(parsed);
            } else {
                uint8_t key[16] = {};
                uint8_t address[16];
                if (xor_address) {
                    if (!transaction) {
                        if (error) *error = "transaction id required for XOR IPv6 address";
                        return false;
                    }
                    key[0] = 0x21; key[1] = 0x12; key[2] = 0xA4; key[3] = 0x42;
                    std::memcpy(key + 4, transaction, 12);
                }
                for (int i = 0; i < 16; ++i)
                    address[i] = static_cast<uint8_t>(data[value + 4u + i] ^ key[i]);
                in6_addr parsed{};
                std::memcpy(&parsed, address, sizeof(address));
                ip = formatV6(parsed);
            }
            port = mapped_port;
            found = true;
        } else if (attr == kAttrErrorCode && len >= 4u) {
            err_reason = "STUN error " + std::to_string(data[value + 2u] & 0x07u) +
                         std::to_string(data[value + 3u]);
        }
        off = value + padded_len;
    }
    if (!found && error) *error = err_reason.empty() ? "no mapped address attribute" : err_reason;
    return found;
}

uint32_t IceAgent::candidatePriority(IceCandidateType type, int localPreference, int component) {
    int typePref = 0;
    switch (type) {
        case IceCandidateType::Host: typePref = 126; break;
        case IceCandidateType::PeerReflexive: typePref = 110; break;
        case IceCandidateType::ServerReflexive: typePref = 100; break;
        case IceCandidateType::Relay: typePref = 0; break;
    }
    const int comp = std::max(1, std::min(component, 256));
    return (static_cast<uint32_t>(typePref) << 24) | (static_cast<uint32_t>(std::max(0, std::min(localPreference, 65535))) << 8) |
           static_cast<uint32_t>(256 - comp);
}

std::string IceAgent::classifyNat(bool mapped, bool portPreserving, bool open, int distinctMappings) {
    if (!mapped) return "blocked";
    if (open) return "open";
    if (distinctMappings > 1) return "symmetric";
    if (portPreserving) return "cone";
    return "restricted-cone";
}

IceAgent::IceAgent() = default;

IceAgent::~IceAgent() { stop(); }

void IceAgent::setConfig(const IceConfig& cfg) {
    std::lock_guard<std::mutex> lock(config_mutex_);
    config_ = cfg;
}

IceConfig IceAgent::config() const {
    std::lock_guard<std::mutex> lock(config_mutex_);
    return config_;
}

void IceAgent::start() {
    if (running_.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.state = IceState::Gathering;
        status_.detail = "Starting ICE gathering";
        status_.next_retry_at_ms = 0;
    }
    thread_ = std::thread(&IceAgent::worker, this);
}

void IceAgent::stop() {
    if (!running_.exchange(false)) {
        std::lock_guard<std::mutex> lock(mutex_);
        (void)lock;
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
        return;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void IceAgent::retryNow() {
    retry_requested_.store(true);
    wake_.notify_all();
    if (!running_.load()) start();
}

IceStatus IceAgent::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

std::vector<IceCandidate> IceAgent::candidates() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return candidates_;
}

void IceAgent::publish(IceState state, const std::string& detail, const std::vector<IceCandidate>& cands,
                       const std::vector<Mapped>& mappings) {
    std::lock_guard<std::mutex> lock(mutex_);
    candidates_ = cands;
    status_.state = state;
    status_.detail = detail;
    status_.candidate_count = static_cast<int>(cands.size());
    status_.updated_at_ms = static_cast<int64_t>(nowMs());
    if (!mappings.empty()) {
        const Mapped& best = mappings.front();
        status_.public_ip = best.ip;
        status_.mapped_port = best.port;
        status_.port_preserving = best.port != 0 && best.port == status_.local_port;
        std::set<std::string> distinct;
        for (const auto& m : mappings) distinct.insert(m.ip + ":" + std::to_string(m.port));
        const bool open = best.ip == status_.local_ip && best.port == status_.local_port;
        status_.nat_type = classifyNat(true, status_.port_preserving, open, static_cast<int>(distinct.size()));
        status_.using_ipv6 = isIpv6Literal(best.ip);
    } else {
        status_.public_ip.clear();
        status_.mapped_port = 0;
        status_.port_preserving = false;
        status_.nat_type = "blocked";
    }
}

bool IceAgent::probeFamily(std::vector<IceCandidate>& out, std::vector<Mapped>& mappings, int family,
                           int timeout_ms) {
    const auto ifs = localInterfaces();
    std::vector<const NetInterface*> usable;
    for (const auto& ni : ifs) {
        if (ni.family == family) usable.push_back(&ni);
    }
    if (usable.empty()) return false;

    native_socket s = ::socket(family, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kInvalid) return false;
    sockaddr_storage bind_addr{};
    if (family == AF_INET) {
        auto* a = reinterpret_cast<sockaddr_in*>(&bind_addr);
        a->sin_family = AF_INET;
        a->sin_addr.s_addr = htonl(INADDR_ANY);
        a->sin_port = 0;
        if (::bind(s, reinterpret_cast<sockaddr*>(a), sizeof(sockaddr_in)) != 0) {
            closeSocket(s);
            return false;
        }
    } else {
        auto* a = reinterpret_cast<sockaddr_in6*>(&bind_addr);
        a->sin6_family = AF_INET6;
        a->sin6_addr = in6addr_any;
        a->sin6_port = 0;
        if (::bind(s, reinterpret_cast<sockaddr*>(a), sizeof(sockaddr_in6)) != 0) {
            closeSocket(s);
            return false;
        }
    }
    setNonBlocking(s);
    uint16_t local_port = 0;
    {
        sockaddr_storage local{};
        socklen_type len = sizeof(local);
        if (getsockname(s, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
            local_port = family == AF_INET ? ntohs(reinterpret_cast<sockaddr_in*>(&local)->sin_port)
                                           : ntohs(reinterpret_cast<sockaddr_in6*>(&local)->sin6_port);
        }
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.local_port = local_port;
        if (!status_.local_ip.empty()) status_.using_ipv6 = family == AF_INET6;
    }
    const IceConfig cfg = config();
    const uint16_t advertised = cfg.transport_port ? cfg.transport_port : local_port;
    for (const auto* ni : usable) {
        IceCandidate c;
        c.type = IceCandidateType::Host;
        c.foundation = "host" + ni->name;
        c.address = ni->ip;
        c.port = advertised;
        c.iface = ni->name;
        c.ipv6 = family == AF_INET6;
        c.priority = candidatePriority(c.type, 65535);
        out.push_back(c);
    }

    struct Target {
        sockaddr_storage addr;
        std::string text;
    };
    std::vector<Target> targets;
    for (const auto& spec : cfg.stun_servers) {
        std::string host;
        uint16_t port = 0;
        if (!splitServerSpec(spec, host, port)) continue;
        auto ips = resolveHost(host, port, family == AF_INET);
        for (const auto& ip : ips) {
            const bool v6 = isIpv6Literal(ip);
            if ((family == AF_INET) != !v6) continue;
            Target t{};
            t.text = ip + ":" + std::to_string(port);
            if (!v6) {
                auto* a = reinterpret_cast<sockaddr_in*>(&t.addr);
                a->sin_family = AF_INET;
                a->sin_port = htons(port);
                inet_pton(AF_INET, ip.c_str(), &a->sin_addr);
            } else {
                auto* a = reinterpret_cast<sockaddr_in6*>(&t.addr);
                a->sin6_family = AF_INET6;
                a->sin6_port = htons(port);
                inet_pton(AF_INET6, ip.c_str(), &a->sin6_addr);
            }
            targets.push_back(t);
            break;  // first address per server is enough
        }
    }
    if (targets.empty()) {
        closeSocket(s);
        return false;
    }

    std::vector<Tx> pending;
    uint64_t seed = nowMs() ^ static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&out));
    for (size_t i = 0; i < targets.size(); ++i) {
        Tx tx{};
        for (int b = 0; b < 12; ++b) {
            seed = seed * 6364136223846793005ull + 1442695040888963407ull;
            tx.id[b] = static_cast<uint8_t>((seed >> 24) & 0xFF);
        }
        tx.server_index = i;
        tx.last_send_ms = nowMs();
        const auto pkt = buildBindingRequest(tx.id);
        sendBinding(s, targets[i].addr, pkt);
        pending.push_back(tx);
    }

    const uint64_t deadline = nowMs() + static_cast<uint64_t>(timeout_ms);
    while (!pending.empty() && nowMs() < deadline) {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(s, &rd);
        timeval tv{0, 60000};  // 60ms slices keep stop() responsive
        const int ready = ::select(static_cast<int>(s) + 1, &rd, nullptr, nullptr, &tv);
        if (ready > 0 && FD_ISSET(s, &rd)) {
            for (int i = 0; i < 4; ++i) {
                uint8_t buf[1500];
                sockaddr_storage from{};
                socklen_type flen = sizeof(from);
                const int n = static_cast<int>(::recvfrom(s, reinterpret_cast<char*>(buf), sizeof(buf), 0,
                                                          reinterpret_cast<sockaddr*>(&from), &flen));
                if (n <= 0) break;
                for (auto it = pending.begin(); it != pending.end(); ++it) {
                    std::string ip;
                    uint16_t port = 0;
                    if (parseBindingResponse(buf, static_cast<size_t>(n), it->id, ip, port, nullptr)) {
                        Mapped m;
                        m.server = targets[it->server_index].text;
                        m.ip = ip;
                        m.port = port;
                        mappings.push_back(m);
                        IceCandidate c;
                        c.type = IceCandidateType::ServerReflexive;
                        c.foundation = "srflx" + std::to_string(mappings.size());
                        c.address = ip;
                        c.port = port;
                        c.ipv6 = isIpv6Literal(ip);
                        c.iface = "stun:" + m.server;
                        c.priority = candidatePriority(c.type, 65535);
                        out.push_back(c);
                        pending.erase(it);
                        break;
                    }
                }
            }
        }
        const uint64_t now = nowMs();
        for (auto& tx : pending) {
            if (now - tx.last_send_ms >= 500) {  // STUN RTO retransmit
                tx.last_send_ms = now;
                sendBinding(s, targets[tx.server_index].addr, buildBindingRequest(tx.id));
            }
        }
    }
    closeSocket(s);
    return !mappings.empty();
}

void IceAgent::gatherRound(std::vector<IceCandidate>& out, std::vector<Mapped>& mappings, bool ipv6) {
    const IceConfig cfg = config();
    probeFamily(out, mappings, ipv6 ? AF_INET6 : AF_INET, cfg.per_server_timeout_ms);
}

void IceAgent::worker() {
    int round = 0;
    int failures = 0;
    while (running_.load()) {
        retry_requested_.store(false);
        IceConfig cfg = config();
        round += 1;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            status_.state = IceState::Gathering;
            status_.detail = round == 1 ? "Contacting STUN servers (IPv4 first)" : "Retrying STUN discovery";
            status_.rounds = round;
            status_.next_retry_at_ms = 0;
            status_.local_ip = primaryLocalIp();
        }

        std::vector<IceCandidate> cands;
        std::vector<Mapped> mappings;
        bool v6_only = false;
        {
            const auto ifs = localInterfaces();
            bool has_v4 = false, has_v6 = false, routable = false;
            for (const auto& ni : ifs) {
                if (ni.family == 4) has_v4 = true;
                else if (ni.family == 6) has_v6 = true;
                if (!ni.link_local) routable = true;
            }
            if (ifs.empty()) {
                publish(IceState::Failed, "No usable network interface. Connect an adapter, then press Retry.", {}, {});
                return;
            }
            v6_only = !has_v4 && has_v6 && cfg.allow_ipv6_fallback;
            if (!routable) {
                // APIPA / link-local only: local calling still works, but no
                // STUN query can succeed. Say exactly why, and keep retrying.
                std::vector<IceCandidate> local_only;
                for (const auto& ni : ifs) {
                    IceCandidate c;
                    c.type = IceCandidateType::Host;
                    c.foundation = "host" + ni.name;
                    c.address = ni.ip;
                    c.port = cfg.transport_port;
                    c.iface = ni.name;
                    c.ipv6 = ni.family == 6;
                    c.priority = candidatePriority(c.type, 65535);
                    local_only.push_back(c);
                }
                const int backoff = cfg.retry_base_ms;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    status_.next_retry_at_ms = static_cast<int64_t>(nowMs()) + backoff;
                }
                publish(IceState::Degraded,
                        "No routable address (link-local 169.254.x.x/fe80:: only). No DHCP lease or gateway: "
                        "LAN calling works, internet STUN cannot. Retrying in " + std::to_string(backoff / 1000) + "s.",
                        local_only, {});
                std::unique_lock<std::mutex> lk(wake_mutex_);
                wake_.wait_for(lk, std::chrono::milliseconds(backoff),
                               [this]() { return !running_.load() || retry_requested_.load(); });
                round = 0;
                continue;
            }
            if (!has_v4 && !has_v6) {
                publish(IceState::Failed, "No IPv4 or IPv6 interface with a routable address. Check the network cable or DHCP.",
                        {}, {});
                return;
            }
        }

        // Hard deadline: one bounded round. Partial results are kept even when
        // the round times out, so the session is never blocked on STUN.
        const uint64_t started = nowMs();
        (void)started;
        gatherRound(cands, mappings, v6_only);
        if (!v6_only && cfg.allow_ipv6_fallback) {
            bool any_srflx = false;
            for (const auto& c : cands) {
                if (c.type == IceCandidateType::ServerReflexive) any_srflx = true;
            }
            if (!any_srflx) gatherRound(cands, mappings, true);  // last resort only
        }

        const bool have_mapping = !mappings.empty();
        if (have_mapping) {
            const std::string detail = "Public mapping " + mappings.front().ip + ":" +
                                       std::to_string(mappings.front().port) + " via " + mappings.front().server +
                                       (mappings.size() > 1 ? " (+" + std::to_string(mappings.size() - 1) + " more)" : "");
            publish(IceState::Ready, detail, cands, mappings);
            break;
        }

        failures += 1;
        if (failures >= std::max(1, cfg.max_rounds) && !retry_requested_.load()) {
            // Stay functional on LAN/direct paths while retrying in background.
            const int backoff = std::min(30000, cfg.retry_base_ms * (1 << std::min(failures - cfg.max_rounds, 3)));
            {
                std::lock_guard<std::mutex> lock(mutex_);
                status_.next_retry_at_ms = static_cast<int64_t>(nowMs()) + backoff;
            }
            publish(IceState::Degraded,
                    "STUN unreachable after " + std::to_string(failures) +
                        " attempts (UDP 3478/19302 may be blocked). LAN/direct calling is active; retrying in " +
                        std::to_string(backoff / 1000) + "s.",
                    cands, mappings);
            std::unique_lock<std::mutex> lk(wake_mutex_);
            wake_.wait_for(lk, std::chrono::milliseconds(backoff),
                           [this]() { return !running_.load() || retry_requested_.load(); });
            failures = 0;
            round = 0;
            continue;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            status_.next_retry_at_ms = 0;
        }
        publish(IceState::Degraded,
                "No public mapping yet (attempt " + std::to_string(failures) + " of " +
                    std::to_string(cfg.max_rounds) + "). Host candidates ready, continuing in LAN/direct mode.",
                cands, mappings);
        std::unique_lock<std::mutex> lk(wake_mutex_);
        wake_.wait_for(lk, std::chrono::milliseconds(700), [this]() { return !running_.load(); });
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (status_.state == IceState::Gathering) status_.state = IceState::Idle;
    }
}

}  // namespace vc
