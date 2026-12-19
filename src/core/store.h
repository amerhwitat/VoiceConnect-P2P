// VoiceConnect P2P - local account / contact / settings / history store.
#pragma once

#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "model.h"
#include "discovery.h"
#include "smart_rnn.h"

namespace vc {

class Store {
public:
    bool load(std::string* error = nullptr);
    bool saveAccounts();
    bool saveSettings();
    bool saveContacts();
    bool saveHistory();
    bool saveDiscoveryCache();
    bool rememberDiscoveredPeer(const DiscoveredPeer& peer);
    DiscoveryCache discoveryCacheSnapshot() const;
    bool mergeRoomDirectory(const std::string& responseJson, std::string* error = nullptr);
    bool mergePeerDirectory(const std::string& responseJson, std::string* error = nullptr);
    bool rememberPeer(const Peer& peer, bool enabled);
    std::vector<Peer> peerCacheSnapshot(bool enabled) const;
    bool clearPeerCache();
    bool observeSmartEvent(const std::string& event);
    bool resetSmartModel();
    SmartProfile smartProfileSnapshot() const;
    int predictNextSmartEvent() const;

    // accounts
    std::vector<Account> accounts;
    std::string active_guid;
    Account* activeAccount();
    Account* findAccount(const std::string& guid);
    Account& createAccount(const std::string& nickname, const std::string& avatarPng = std::string());
    bool selectAccount(const std::string& guid);
    void touchActive();

    // contacts
    std::vector<Contact> contacts;
    Contact* findContact(const std::string& guid);
    const Contact* findContact(const std::string& guid) const;
    Contact& upsertContact(const Contact& c);
    bool removeContact(const std::string& guid);
    std::string exportContacts() const;
    int importContacts(const std::string& json, std::string* error = nullptr);

    // settings
    Settings settings;

    // chat history, keyed by thread ("global", "#<lobby>", contact guid)
    std::map<std::string, std::vector<ChatMessage>> history;
    void appendMessage(const ChatMessage& m);

    std::string dir() const;
    std::string accountsPath() const;
    std::string contactsPath() const;
    std::string settingsPath() const;
    std::string historyPath() const;
    std::string discoveryCachePath() const;
    std::string peerCachePath() const;
    std::string smartModelPath() const;

private:
    mutable std::mutex discovery_mutex_;
    DiscoveryCache discovery_cache_;
    mutable std::mutex peer_cache_mutex_;
    std::vector<Peer> peer_cache_;
    mutable std::mutex smart_profile_mutex_;
    SmartProfile smart_profile_;
    SmartRnn smart_rnn_;
    bool writePeerCacheLocked();
    bool writeDiscoveryCacheLocked();
    bool writeJson(const std::string& path, const Json& j);
    Json readJson(const std::string& path);
};

}  // namespace vc
