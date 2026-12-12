// Consent-based peer, room, public-IP and proxy discovery.
// Directory records are accepted only from explicitly configured HTTPS endpoints.
// Proxy credentials are deliberately excluded from this module and its JSON output.
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "json.h"

namespace vc {

struct DiscoveryEndpoint {
    std::string url;
    std::string kind; // "public-ip" | "directory"
    bool enabled = true;
};

struct DiscoveredPeer {
    std::string id;
    std::string nickname;
    std::string address;
    uint16_t port = 0;
    std::string room_id;
    int64_t expires_at = 0;
    int64_t last_seen = 0;
    std::string source;
};

struct DiscoveredRoom {
    std::string id;
    std::string name;
    std::string host_id;
    std::string host_address;
    uint16_t port = 0;
    uint32_t members = 0;
    uint32_t max_members = 0;
    int64_t expires_at = 0;
    int64_t last_seen = 0;
    std::string source;
};

struct PublicIpObservation {
    std::string address;
    int family = 0; // 4 or 6
    std::string source;
    int64_t observed_at = 0;
};

struct ProxyCandidate {
    std::string endpoint; // no credentials
    std::string scheme;   // http | https | socks5
    std::string trust = "unverified";
    bool reachable = false;
    bool enabled = false; // never auto-enable an untrusted proxy
    int latency_ms = -1;
    int64_t checked_at = 0;
};

struct DiscoveryConfig {
    bool consent_public_ip = false;
    bool consent_directory = false;
    bool include_public_ip_in_model_context = false;
    bool persist_public_ip = false;
    uint32_t max_records = 500;
    std::vector<DiscoveryEndpoint> endpoints;
};

class DiscoveryModule {
public:
    // The host application supplies a TLS-verifying HTTPS fetcher. It must
    // reject certificate errors, redirects to non-HTTPS URLs and oversized
    // responses. This keeps TLS policy in the platform networking adapter.
    using Fetcher = std::function<bool(const std::string& url, std::string& body,
                                       std::string* error)>;

    DiscoveryModule();

    void configure(const DiscoveryConfig& config);
    DiscoveryConfig config() const;
    void setFetcher(Fetcher fetcher);

    // Network access occurs only after the corresponding consent flag is set.
    // Directory URLs must be explicitly configured and HTTPS-only.
    bool discover(std::string* error = nullptr);
    bool ingestPublicIp(const std::string& sourceUrl, const std::string& response,
                        std::string* error = nullptr);
    size_t ingestDirectory(const std::string& sourceUrl, const std::string& json,
                           std::string* error = nullptr);

    // Manually configured proxies are diagnostics-only until the user enables
    // them in Settings. Public proxy scraping and implicit routing are absent.
    bool addProxyCandidate(const std::string& endpoint, std::string* error = nullptr);
    bool updateProxyHealth(const std::string& endpoint, bool reachable, int latencyMs);

    Json snapshot() const;
    Json modelContext() const;
    bool save(const std::string& path, std::string* error = nullptr) const;
    bool load(const std::string& path, std::string* error = nullptr);

    static bool validHttpsUrl(const std::string& url);
    static bool validIpAddress(const std::string& address, int* family = nullptr);
    static bool isPublicIpAddress(const std::string& address);

private:
    mutable std::mutex mutex_;
    DiscoveryConfig config_;
    Fetcher fetcher_;
    std::vector<PublicIpObservation> public_ips_;
    std::vector<DiscoveredPeer> peers_;
    std::vector<DiscoveredRoom> rooms_;
    std::vector<ProxyCandidate> proxies_;
};

} // namespace vc
