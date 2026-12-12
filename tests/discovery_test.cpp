#include <cstdio>
#include <string>
#include "discovery.h"

using namespace vc;
int main() {
    int failed=0;
    auto check=[&](bool ok,const char* label){if(!ok){std::printf("FAIL %s\n",label);++failed;}};
    check(DiscoveryModule::validHttpsUrl("https://directory.example/api"),"https accepted");
    check(!DiscoveryModule::validHttpsUrl("http://directory.example/api"),"http rejected for directory");
    check(!DiscoveryModule::validHttpsUrl("https://user:pass@example.net"),"userinfo rejected");
    check(DiscoveryModule::isPublicIpAddress("8.8.8.8"),"public ipv4");
    check(!DiscoveryModule::isPublicIpAddress("192.168.1.5"),"private ipv4");
    check(!DiscoveryModule::isPublicIpAddress("100.64.0.1"),"cgnat ipv4");
    check(DiscoveryModule::isPublicIpAddress("2606:4700:4700::1111"),"public ipv6");
    check(!DiscoveryModule::isPublicIpAddress("fc00::1"),"ula ipv6");
    DiscoveryModule d;
    DiscoveryConfig cfg;
    cfg.consent_public_ip=true;
    cfg.include_public_ip_in_model_context=true;
    d.configure(cfg);
    std::string error;
    check(d.ingestPublicIp("https://api.ipify.org","8.8.8.8",&error),"ingest public ip");
    check(!d.ingestPublicIp("https://api.ipify.org","192.168.1.2",&error),"reject private ip");
    const std::string json=R"({"peers":[{"id":"peer-1","nickname":"Peer One","address":"8.8.4.4","port":43100,"expires_at":4102444800}],"rooms":[{"id":"room-1","name":"Test Room","host_id":"peer-1","host_address":"1.1.1.1","port":43110,"members":2,"max_members":8}]})";
    check(d.ingestDirectory("https://directory.example/v1",json,&error)==2,"ingest peer and room");
    check(d.modelContext().getInt("peer_count")==1,"RNN context count");
    check(d.modelContext().getString("public_ip")=="8.8.8.8","explicit public IP model context");
    check(d.snapshot()["peers"].size()==1,"JSON peer output");
    check(d.addProxyCandidate("socks5://127.0.0.1:9050",&error),"manual proxy candidate");
    check(!d.addProxyCandidate("ftp://proxy.example:21",&error),"reject unsupported proxy scheme");
    check(d.updateProxyHealth("socks5://127.0.0.1:9050",true,12),"proxy health");
    check(d.snapshot()["proxy_candidates"].at(0).getBool("enabled")==false,"proxy remains opt-in");
    return failed ? 1 : 0;
}
