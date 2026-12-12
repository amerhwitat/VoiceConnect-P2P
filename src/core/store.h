// VoiceConnect P2P - local account / contact / settings / history store.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "model.h"
#include "discovery.h"

namespace vc {

class Store {
public:
    bool load(std::string* error = nullptr);
    bool saveAccounts();
    bool saveSettings();
    bool saveContacts();
    bool saveHistory();
    bool saveDiscoveryCache();
    bool mergeRoomDirectory(const std::string& responseJson, std::string* error = nullptr);
    bool mergePeerDirectory(const std::string& responseJson, std::string* error = nullptr);
    DiscoveryCache& discoveryCache() { return discovery_cache_; }
    const DiscoveryCache& discoveryCache() const { return discovery_cache_; }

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
    DiscoveryCache discovery_cache_;
    void appendMessage(const ChatMessage& m);

    std::string dir() const;
    std::string accountsPath() const;
    std::string contactsPath() const;
    std::string settingsPath() const;
    std::string historyPath() const;
    std::string discoveryCachePath() const;

private:
    bool writeJson(const std::string& path, const Json& j);
    Json readJson(const std::string& path);
};

}  // namespace vc
