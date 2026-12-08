// VoiceConnect P2P - local account / contact / settings / history store.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "model.h"
#include "smart_rnn.h"

namespace vc {

class Store {
public:
    bool load(std::string* error = nullptr);
    bool saveAccounts();
    bool saveSettings();
    bool saveContacts();
    bool saveHistory();
    bool savePeerCache();
    bool saveSmartModel();
    bool observeSmartEvent(const std::string& event);
    bool resetSmartModel();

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

    // Last-known peer endpoints; loaded offline and refreshed on discovery.
    std::vector<Peer> peer_cache;

    // Privacy-preserving local usage profile; no message text or peer IDs.
    SmartProfile smart_profile;
    SmartRnn smart_rnn;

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
    std::string peerCachePath() const;
    std::string smartModelPath() const;
    std::string smartRnnPath() const;

private:
    bool writeJson(const std::string& path, const Json& j);
    Json readJson(const std::string& path);
};

}  // namespace vc
