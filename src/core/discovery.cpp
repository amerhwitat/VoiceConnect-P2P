#include "discovery.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <utility>
#include <ctime>
#include <set>

#include "util.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#endif

namespace vc {
namespace {

constexpr size_t kMaxResponseBytes = 1024 * 1024;
constexpr int64_t kMaxTtlSeconds = 7 * 24 * 60 * 60;

bool safeText(const std::string& s, size_t max) {
    return !s.empty() && s.size() <= max && s.find('\0') == std::string::npos;
}

bool parseEndpoint(const std::string& url, std::string& scheme) {
    const auto sep = url.find("://");
    if (sep == std::string::npos) return false;
    scheme = toLower(url.substr(0, sep));
    if (scheme != "https" && scheme != "http" && scheme != "socks5") return false;
    const std::string rest = url.substr(sep + 3);
    if (rest.empty() || rest.find('@') != std::string::npos ||
        rest.find_first_of(" \r\n\t") != std::string::npos) return false;
    const auto slash = rest.find('/');
    const std::string authority = rest.substr(0, slash);
    return !authority.empty() && authority.find(':') != 0;
}

bool isPrivateV4(const std::string& address) {
    unsigned a=0,b=0,c=0,d=0;
    if (std::sscanf(address.c_str(), "%u.%u.%u.%u", &a,&b,&c,&d) != 4) return true;
    if (a == 10 || a == 127 || a == 0 || a >= 224) return true;
    if (a == 169 && b == 254) return true;
    if (a == 172 && b >= 16 && b <= 31) return true;
    if (a == 192 && b == 168) return true;
    if (a == 100 && b >= 64 && b <= 127) return true; // shared CGNAT space
    if (a == 192 && b == 0 && c == 2) return true;
    if (a == 198 && (b == 18 || b == 19 || (b == 51 && c == 100))) return true;
    if (a == 203 && b == 0 && c == 113) return true;
    return false;
}

bool isPrivateV6(const std::string& address) {
    unsigned char bytes[16]{};
    if (inet_pton(AF_INET6, address.c_str(), bytes) != 1) return true;
    if (IN6_IS_ADDR_LOOPBACK(reinterpret_cast<const in6_addr*>(bytes)) ||
        IN6_IS_ADDR_UNSPECIFIED(reinterpret_cast<const in6_addr*>(bytes)) ||
        IN6_IS_ADDR_LINKLOCAL(reinterpret_cast<const in6_addr*>(bytes)) ||
        IN6_IS_ADDR_MULTICAST(reinterpret_cast<const in6_addr*>(bytes))) return true;
    if ((bytes[0] & 0xFE) == 0xFC) return true; // unique-local
    if (bytes[0] == 0x20 && bytes[1] == 0x01 && bytes[2] == 0x0D && bytes[3] == 0xB8)
        return true; // documentation prefix
    return false;
}

int64_t boundedExpiry(const Json& item, int64_t now) {
    const int64_t supplied = item.getInt("expires_at", 0);
    if (supplied <= 0) return now + 300;
    return std::min(supplied, now + kMaxTtlSeconds);
}

Json peerJson(const DiscoveredPeer& p) {
    Json j=Json::object();
    j.set("id",p.id); j.set("nickname",p.nickname); j.set("address",p.address);
    j.set("port",p.port); j.set("room_id",p.room_id); j.set("expires_at",p.expires_at);
    j.set("last_seen",p.last_seen); j.set("source",p.source);
    return j;
}
Json roomJson(const DiscoveredRoom& r) {
    Json j=Json::object();
    j.set("id",r.id); j.set("name",r.name); j.set("host_id",r.host_id);
    j.set("host_address",r.host_address); j.set("port",r.port);
    j.set("members",r.members); j.set("max_members",r.max_members);
    j.set("expires_at",r.expires_at); j.set("last_seen",r.last_seen); j.set("source",r.source);
    return j;
}

} // namespace

DiscoveryModule::DiscoveryModule() {
    config_.endpoints = {
        {"https://api.ipify.org", "public-ip", true},
        {"https://api64.ipify.org", "public-ip", true},
        {"https://ident.me", "public-ip", true}
    };
}

void DiscoveryModule::configure(const DiscoveryConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto endpoints = config.endpoints.empty() ? config_.endpoints : config.endpoints;
    config_ = config;
    config_.endpoints = endpoints;
    if (config_.max_records == 0) config_.max_records = 1;
    config_.max_records = std::min<uint32_t>(config_.max_records, 5000);
    config_.endpoints.erase(std::remove_if(config_.endpoints.begin(), config_.endpoints.end(),
        [](const DiscoveryEndpoint& e) {
            if (e.kind == "public-ip") return !validHttpsUrl(e.url);
            return e.kind != "directory" || !validHttpsUrl(e.url);
        }), config_.endpoints.end());
}

DiscoveryConfig DiscoveryModule::config() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_;
}

void DiscoveryModule::setFetcher(Fetcher fetcher) {
    std::lock_guard<std::mutex> lock(mutex_);
    fetcher_ = std::move(fetcher);
}

bool DiscoveryModule::validHttpsUrl(const std::string& url) {
    std::string scheme;
    return parseEndpoint(url, scheme) && scheme == "https";
}

bool DiscoveryModule::validIpAddress(const std::string& address, int* family) {
    unsigned char bytes[16]{};
    if (inet_pton(AF_INET, address.c_str(), bytes) == 1) {
        if (family) *family=4;
        return true;
    }
    if (inet_pton(AF_INET6, address.c_str(), bytes) == 1) {
        if (family) *family=6;
        return true;
    }
    return false;
}

bool DiscoveryModule::isPublicIpAddress(const std::string& address) {
    int family=0;
    if (!validIpAddress(address,&family)) return false;
    if (family==4) return !isPrivateV4(address);
    return !isPrivateV6(address);
}

bool DiscoveryModule::ingestPublicIp(const std::string& sourceUrl, const std::string& response,
                                     std::string* error) {
    if (!validHttpsUrl(sourceUrl) || response.size() > 4096) {
        if (error) *error="invalid HTTPS source or oversized IP response";
        return false;
    }
    std::string address=trim(response);
    Json parsed=Json::parse(response);
    if (parsed.isObject()) address=trim(parsed.getString("ip"));
    if (!isPublicIpAddress(address)) {
        if (error) *error="response did not contain a globally routable IP address";
        return false;
    }
    PublicIpObservation observation;
    observation.address=address;
    validIpAddress(address,&observation.family);
    observation.source=sourceUrl;
    observation.observed_at=nowSec();
    std::lock_guard<std::mutex> lock(mutex_);
    auto it=std::find_if(public_ips_.begin(),public_ips_.end(),[&](const auto& p){return p.address==address;});
    if (it==public_ips_.end()) public_ips_.push_back(observation);
    else *it=observation;
    while (public_ips_.size()>8) public_ips_.erase(public_ips_.begin());
    return true;
}

size_t DiscoveryModule::ingestDirectory(const std::string& sourceUrl, const std::string& body,
                                       std::string* error) {
    if (!validHttpsUrl(sourceUrl) || body.size()>kMaxResponseBytes) {
        if (error) *error="directory must be HTTPS and response must be <= 1 MiB";
        return 0;
    }
    std::string parseError;
    Json root=Json::parse(body,&parseError);
    if (!root.isObject()) {
        if (error) *error=parseError.empty() ? "directory response must be a JSON object" : parseError;
        return 0;
    }
    const int64_t now=nowSec();
    std::vector<DiscoveredPeer> peers;
    std::vector<DiscoveredRoom> rooms;
    const Json& peerArray=root["peers"];
    if (peerArray.isArray()) {
        for (const Json& item:peerArray.elements()) {
            DiscoveredPeer p;
            p.id=trim(item.getString("id"));
            p.nickname=sanitizeName(item.getString("nickname"),48);
            p.address=trim(item.getString("address"));
            const int64_t port=item.getInt("port",0);
            if (!safeText(p.id,128) || !validIpAddress(p.address) ||
                !isPublicIpAddress(p.address) || port<1 || port>65535) continue;
            p.port=static_cast<uint16_t>(port);
            p.room_id=trim(item.getString("room_id"));
            p.expires_at=boundedExpiry(item,now);
            if (p.expires_at <= now) continue;
            p.last_seen=now;
            p.source=sourceUrl;
            peers.push_back(std::move(p));
        }
    }
    const Json& roomArray=root["rooms"];
    if (roomArray.isArray()) {
        for (const Json& item:roomArray.elements()) {
            DiscoveredRoom r;
            r.id=trim(item.getString("id"));
            r.name=sanitizeName(item.getString("name"),64);
            r.host_id=trim(item.getString("host_id"));
            r.host_address=trim(item.getString("host_address"));
            const int64_t port=item.getInt("port",0);
            const int64_t members=item.getInt("members",0);
            const int64_t maximum=item.getInt("max_members",0);
            if (!safeText(r.id,128) || r.name.empty() || !validIpAddress(r.host_address) ||
                !isPublicIpAddress(r.host_address) || port<1 || port>65535 ||
                members<0 || maximum<1 || members>maximum || maximum>10000) continue;
            r.port=static_cast<uint16_t>(port);
            r.members=static_cast<uint32_t>(members);
            r.max_members=static_cast<uint32_t>(maximum);
            r.expires_at=boundedExpiry(item,now);
            if (r.expires_at <= now) continue;
            r.last_seen=now;
            r.source=sourceUrl;
            rooms.push_back(std::move(r));
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    peers_.erase(std::remove_if(peers_.begin(),peers_.end(),[&](const auto& p){return p.expires_at<=now;}),peers_.end());
    rooms_.erase(std::remove_if(rooms_.begin(),rooms_.end(),[&](const auto& r){return r.expires_at<=now;}),rooms_.end());
    for (auto& p:peers) {
        auto it=std::find_if(peers_.begin(),peers_.end(),[&](const auto& old){return old.id==p.id;});
        if (it==peers_.end()) peers_.push_back(std::move(p)); else *it=std::move(p);
    }
    for (auto& r:rooms) {
        auto it=std::find_if(rooms_.begin(),rooms_.end(),[&](const auto& old){return old.id==r.id;});
        if (it==rooms_.end()) rooms_.push_back(std::move(r)); else *it=std::move(r);
    }
    const size_t cap=config_.max_records;
    while (peers_.size()>cap) peers_.erase(peers_.begin());
    while (rooms_.size()>cap) rooms_.erase(rooms_.begin());
    return peers.size()+rooms.size();
}

bool DiscoveryModule::discover(std::string* error) {
    Fetcher fetcher;
    DiscoveryConfig cfg;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fetcher=fetcher_;
        cfg=config_;
    }
    if (!fetcher) {
        if (error) *error="no TLS-verifying HTTPS fetcher is configured";
        return false;
    }
    bool any=false;
    std::string lastError;
    for (const auto& endpoint:cfg.endpoints) {
        if (!endpoint.enabled) continue;
        if (endpoint.kind=="public-ip" && !cfg.consent_public_ip) continue;
        if (endpoint.kind=="directory" && !cfg.consent_directory) continue;
        if (!validHttpsUrl(endpoint.url)) continue;
        std::string body, fetchError;
        if (!fetcher(endpoint.url,body,&fetchError)) { lastError=fetchError; continue; }
        if (endpoint.kind=="public-ip")
            any=ingestPublicIp(endpoint.url,body,&lastError)||any;
        else if (endpoint.kind=="directory")
            any=(ingestDirectory(endpoint.url,body,&lastError)>0)||any;
    }
    if (!any && error) *error=lastError.empty() ? "no consented discovery endpoints returned usable records" : lastError;
    return any;
}

bool DiscoveryModule::addProxyCandidate(const std::string& endpoint, std::string* error) {
    std::string scheme;
    if (!parseEndpoint(endpoint,scheme)) {
        if (error) *error="proxy must be an explicit http://, https:// or socks5:// endpoint";
        return false;
    }
    ProxyCandidate p;
    p.endpoint=endpoint.substr(0,endpoint.find('@')); // credentials are not accepted or stored
    p.scheme=scheme;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it=std::find_if(proxies_.begin(),proxies_.end(),[&](const auto& old){return old.endpoint==p.endpoint;});
    if (it==proxies_.end()) proxies_.push_back(p); else *it=p;
    return true;
}

bool DiscoveryModule::updateProxyHealth(const std::string& endpoint, bool reachable, int latencyMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it=std::find_if(proxies_.begin(),proxies_.end(),[&](const auto& p){return p.endpoint==endpoint;});
    if (it==proxies_.end()) return false;
    it->reachable=reachable;
    it->latency_ms=reachable ? std::max(0,latencyMs) : -1;
    it->checked_at=nowSec();
    return true;
}

Json DiscoveryModule::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Json root=Json::object();
    root.set("schema","VOICECONNECT-DISCOVERY-1");
    root.set("generated_at",nowSec());
    root.set("consent_public_ip",config_.consent_public_ip);
    root.set("consent_directory",config_.consent_directory);
    root.set("include_public_ip_in_model_context",config_.include_public_ip_in_model_context);
    root.set("persist_public_ip",config_.persist_public_ip);
    Json endpoints=Json::array();
    for (const auto& e:config_.endpoints) { Json j=Json::object(); j.set("url",e.url); j.set("kind",e.kind); j.set("enabled",e.enabled); endpoints.push(j); }
    root.set("endpoints",endpoints);
    Json ips=Json::array();
    if (config_.persist_public_ip)
        for (const auto& p:public_ips_) {
            Json j=Json::object(); j.set("address",p.address); j.set("family",p.family);
            j.set("source",p.source); j.set("observed_at",p.observed_at); ips.push(j);
        }
    root.set("public_ip_observations",ips);
    Json peers=Json::array(); for(const auto& p:peers_) peers.push(peerJson(p)); root.set("peers",peers);
    Json rooms=Json::array(); for(const auto& r:rooms_) rooms.push(roomJson(r)); root.set("rooms",rooms);
    Json proxies=Json::array();
    for(const auto& p:proxies_) {
        Json j=Json::object(); j.set("endpoint",p.endpoint); j.set("scheme",p.scheme);
        j.set("trust",p.trust); j.set("reachable",p.reachable); j.set("enabled",p.enabled);
        j.set("latency_ms",p.latency_ms); j.set("checked_at",p.checked_at); proxies.push(j);
    }
    root.set("proxy_candidates",proxies);
    return root;
}

Json DiscoveryModule::modelContext() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Json ctx=Json::object();
    ctx.set("schema","VOICECONNECT-RNN-DISCOVERY-CONTEXT-1");
    ctx.set("generated_at",nowSec());
    ctx.set("peer_count",static_cast<uint32_t>(peers_.size()));
    ctx.set("room_count",static_cast<uint32_t>(rooms_.size()));
    ctx.set("reachable_proxy_count",static_cast<uint32_t>(std::count_if(proxies_.begin(),proxies_.end(),
        [](const ProxyCandidate& p){return p.reachable;})));
    Json peers=Json::array();
    for(const auto& p:peers_) {
        Json j=Json::object(); j.set("id",p.id); j.set("nickname",p.nickname);
        j.set("room_id",p.room_id); j.set("expires_at",p.expires_at); peers.push(j);
    }
    ctx.set("peers",peers);
    Json rooms=Json::array();
    for(const auto& r:rooms_) {
        Json j=Json::object(); j.set("id",r.id); j.set("name",r.name);
        j.set("members",r.members); j.set("capacity",r.max_members); rooms.push(j);
    }
    ctx.set("rooms",rooms);
    if (config_.consent_public_ip && config_.include_public_ip_in_model_context && !public_ips_.empty()) {
        ctx.set("public_ip",public_ips_.back().address);
        ctx.set("public_ip_family",public_ips_.back().family);
    }
    return ctx;
}

bool DiscoveryModule::save(const std::string& path, std::string* error) const {
    if (path.empty() || !writeFileAtomic(path,snapshot().dump(2))) {
        if (error) *error="failed to write discovery JSON";
        return false;
    }
    return true;
}

bool DiscoveryModule::load(const std::string& path, std::string* error) {
    std::string data;
    if (!readFile(path,data) || data.size()>4*kMaxResponseBytes) {
        if (error) *error="cannot read discovery JSON or file is oversized";
        return false;
    }
    std::string parseError;
    Json root=Json::parse(data,&parseError);
    if (!root.isObject() || root.getString("schema")!="VOICECONNECT-DISCOVERY-1") {
        if (error) *error=parseError.empty() ? "unsupported discovery JSON schema" : parseError;
        return false;
    }
    // Re-ingest records through the same validators. Stored records are never
    // trusted merely because they came from a local JSON file.
    const std::string source="https://local-cache.invalid";
    Json directory=Json::object();
    directory.set("peers",root["peers"]);
    directory.set("rooms",root["rooms"]);
    ingestDirectory(source,directory.dump(),nullptr);
    if (root["public_ip_observations"].isArray()) {
        for (const Json& p:root["public_ip_observations"].elements())
            ingestPublicIp(p.getString("source"),p.getString("address"),nullptr);
    }
    if (root["proxy_candidates"].isArray()) {
        for (const Json& p:root["proxy_candidates"].elements())
            addProxyCandidate(p.getString("endpoint"),nullptr);
    }
    return true;
}

} // namespace vc
