#include "store.h"

#include <algorithm>
#include <set>

#include "util.h"

namespace vc {

std::string Account::shortGuidOf(const std::string& guid) { return shortGuid(guid); }

bool Store::load(std::string* error) {
    ensureDir(dir());

    Json accts = readJson(accountsPath());
    accounts.clear();
    if (accts.has("accounts")) {
        for (const auto& e : accts["accounts"].elements()) accounts.push_back(Account::fromJson(e));
    }
    active_guid = accts.getString("active");

    if (accounts.empty()) {
        Json prof = readJson(joinPath(dir(), "profile.json"));
        std::string legacyGuid = prof.getString("guid");
        if (!legacyGuid.empty()) {
            Account a;
            a.guid = legacyGuid;
            a.nickname = prof.getString("nickname", "You");
            a.tag = shortGuid(a.guid);
            a.avatar_b64 = prof.getString("avatar");
            a.created = prof.getInt("created", nowSec());
            a.last_used = nowSec();
            accounts.push_back(a);
            active_guid = a.guid;
            saveAccounts();
        }
    }
    if (accounts.empty()) {
        createAccount("You");
        saveAccounts();
    }
    if (active_guid.empty() || !findAccount(active_guid)) active_guid = accounts.front().guid;

    Json st = readJson(settingsPath());
    if (st.isObject()) settings = Settings::fromJson(st);

    Json ct = readJson(contactsPath());
    contacts.clear();
    if (ct.has("contacts")) {
        for (const auto& e : ct["contacts"].elements()) contacts.push_back(Contact::fromJson(e));
    } else if (ct.isArray()) {
        for (const auto& e : ct.elements()) contacts.push_back(Contact::fromJson(e));
    }

    Json hist = readJson(historyPath());
    history.clear();
    if (hist.has("threads")) {
        for (const auto& t : hist["threads"].items()) {
            std::vector<ChatMessage> msgs;
            for (const auto& m : t.second.elements()) msgs.push_back(ChatMessage::fromJson(m));
            history[t.first] = std::move(msgs);
        }
    }
    if (error) error->clear();
    return true;
}

Json Store::readJson(const std::string& path) {
    std::string raw;
    if (!readFile(path, raw) || raw.empty()) return Json();
    std::string err;
    Json j = Json::parse(raw, &err);
    return j;
}

bool Store::writeJson(const std::string& path, const Json& j) { return writeFileAtomic(path, j.dump(2) + "\n"); }

bool Store::exportBackup(const std::string& path, std::string* error) const {
    if (path.empty()) {
        if (error) *error = "backup path is empty";
        return false;
    }
    Json root = Json::object();
    root.set("format", "voiceconnect-p2p-backup");
    root.set("version", 1);
    root.set("exported_at", nowSec());

    Json accts = Json::array();
    for (const auto& account : accounts) accts.push(account.toJson());
    root.set("accounts", accts);
    root.set("active", active_guid);

    Json settingsCopy = settings.toJson();
    // A portable backup should not silently export proxy credentials. A user
    // can re-enter them on the target device after restore.
    settingsCopy.set("proxy_user", "");
    settingsCopy.set("proxy_pass", "");
    root.set("settings", settingsCopy);

    Json ct = Json::array();
    for (const auto& contact : contacts) ct.push(contact.toJson());
    root.set("contacts", ct);

    Json threads = Json::object();
    for (const auto& thread : history) {
        Json messages = Json::array();
        for (const auto& message : thread.second) messages.push(message.toJson());
        threads.set(thread.first, messages);
    }
    root.set("threads", threads);

    if (!writeFileAtomic(path, root.dump(2) + "\n")) {
        if (error) *error = "could not write backup file";
        return false;
    }
    if (error) error->clear();
    return true;
}

bool Store::restoreBackup(const std::string& path, bool restoreSecrets, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::string raw;
    if (!readFile(path, raw) || raw.empty()) return fail("backup file is missing or empty");
    std::string parseError;
    Json root = Json::parse(raw, &parseError);
    if (!parseError.empty() || !root.isObject()) return fail("backup JSON is invalid: " + parseError);
    if (root.getString("format") != "voiceconnect-p2p-backup" || root.getInt("version") != 1)
        return fail("unsupported backup format or version");
    if (!root["accounts"].isArray() || !root["contacts"].isArray() ||
        !root["settings"].isObject() || !root["threads"].isObject())
        return fail("backup is missing required account, contact, settings, or history data");

    std::vector<Account> restoredAccounts;
    std::set<std::string> accountIds;
    for (const auto& item : root["accounts"].elements()) {
        Account account = Account::fromJson(item);
        if (account.guid.empty() || !accountIds.insert(account.guid).second)
            return fail("backup contains an empty or duplicate account identifier");
        restoredAccounts.push_back(std::move(account));
    }
    const std::string restoredActive = root.getString("active");
    if (restoredAccounts.empty() || accountIds.count(restoredActive) == 0)
        return fail("backup active account does not match its account list");

    std::vector<Contact> restoredContacts;
    std::set<std::string> contactIds;
    for (const auto& item : root["contacts"].elements()) {
        Contact contact = Contact::fromJson(item);
        if (contact.guid.empty() || !contactIds.insert(contact.guid).second)
            return fail("backup contains an empty or duplicate contact identifier");
        restoredContacts.push_back(std::move(contact));
    }

    std::map<std::string, std::vector<ChatMessage>> restoredHistory;
    for (const auto& thread : root["threads"].items()) {
        if (!thread.second.isArray()) return fail("backup contains a malformed history thread");
        std::vector<ChatMessage> messages;
        for (const auto& item : thread.second.elements()) messages.push_back(ChatMessage::fromJson(item));
        restoredHistory.emplace(thread.first, std::move(messages));
    }

    Settings restoredSettings = Settings::fromJson(root["settings"]);
    if (!restoreSecrets) {
        restoredSettings.proxy_user = settings.proxy_user;
        restoredSettings.proxy_pass = settings.proxy_pass;
    }

    // Snapshot the old on-disk state. Each file replacement is atomic; if a
    // later replacement fails, roll back every file already replaced.
    struct PreviousFile { std::string path; Json value; };
    std::vector<PreviousFile> previous{
        {accountsPath(), readJson(accountsPath())},
        {settingsPath(), readJson(settingsPath())},
        {contactsPath(), readJson(contactsPath())},
        {historyPath(), readJson(historyPath())}
    };

    Json accountRoot = Json::object();
    Json accountArray = Json::array();
    for (const auto& account : restoredAccounts) accountArray.push(account.toJson());
    accountRoot.set("accounts", accountArray);
    accountRoot.set("active", restoredActive);

    Json contactRoot = Json::object();
    Json contactArray = Json::array();
    for (const auto& contact : restoredContacts) contactArray.push(contact.toJson());
    contactRoot.set("version", 1);
    contactRoot.set("contacts", contactArray);

    Json historyRoot = Json::object();
    Json threadRoot = Json::object();
    for (const auto& thread : restoredHistory) {
        Json messages = Json::array();
        for (const auto& message : thread.second) messages.push(message.toJson());
        threadRoot.set(thread.first, messages);
    }
    historyRoot.set("threads", threadRoot);

    const Json replacements[] = {accountRoot, restoredSettings.toJson(), contactRoot, historyRoot};
    size_t written = 0;
    for (; written < previous.size(); ++written) {
        if (!writeJson(previous[written].path, replacements[written])) {
            while (written > 0) {
                --written;
                writeJson(previous[written].path, previous[written].value);
            }
            return fail("restore failed while writing application data; previous files were rolled back");
        }
    }

    accounts = std::move(restoredAccounts);
    active_guid = restoredActive;
    contacts = std::move(restoredContacts);
    history = std::move(restoredHistory);
    settings = std::move(restoredSettings);
    if (error) error->clear();
    return true;
}

bool Store::saveAccounts() {
    Json root = Json::object();
    Json arr = Json::array();
    for (const auto& a : accounts) arr.push(a.toJson());
    root.set("accounts", arr);
    root.set("active", active_guid);
    return writeJson(accountsPath(), root);
}

bool Store::saveSettings() { return writeJson(settingsPath(), settings.toJson()); }

bool Store::saveContacts() {
    Json root = Json::object();
    Json arr = Json::array();
    for (const auto& c : contacts) arr.push(c.toJson());
    root.set("version", 1);
    root.set("contacts", arr);
    return writeJson(contactsPath(), root);
}

bool Store::saveHistory() {
    Json root = Json::object();
    Json threads = Json::object();
    for (const auto& t : history) {
        Json arr = Json::array();
        size_t start = t.second.size() > 400 ? t.second.size() - 400 : 0;
        for (size_t i = start; i < t.second.size(); ++i) arr.push(t.second[i].toJson());
        threads.set(t.first, arr);
    }
    root.set("threads", threads);
    return writeJson(historyPath(), root);
}

Account* Store::activeAccount() { return findAccount(active_guid); }

Account* Store::findAccount(const std::string& guid) {
    for (auto& a : accounts)
        if (a.guid == guid) return &a;
    return nullptr;
}

Account& Store::createAccount(const std::string& nickname, const std::string& avatarPng) {
    Account a;
    a.guid = makeGuid();
    a.tag = shortGuid(a.guid);
    a.nickname = nickname.empty() ? "You" : nickname;
    a.avatar_b64 = avatarPng;
    a.created = nowSec();
    a.last_used = a.created;
    accounts.push_back(a);
    active_guid = a.guid;
    saveAccounts();
    return accounts.back();
}

bool Store::selectAccount(const std::string& guid) {
    Account* a = findAccount(guid);
    if (!a) return false;
    active_guid = guid;
    a->last_used = nowSec();
    saveAccounts();
    return true;
}

void Store::touchActive() {
    if (Account* a = activeAccount()) {
        a->last_used = nowSec();
    }
}

Contact* Store::findContact(const std::string& guid) {
    for (auto& c : contacts)
        if (c.guid == guid) return &c;
    return nullptr;
}

const Contact* Store::findContact(const std::string& guid) const {
    for (const auto& c : contacts)
        if (c.guid == guid) return &c;
    return nullptr;
}

Contact& Store::upsertContact(const Contact& c) {
    if (Contact* existing = findContact(c.guid)) {
        if (!c.nickname.empty()) existing->nickname = c.nickname;
        if (!c.avatar_b64.empty()) existing->avatar_b64 = c.avatar_b64;
        if (!c.ip.empty()) existing->ip = c.ip;
        if (c.voice_port) existing->voice_port = c.voice_port;
        if (c.presence_port) existing->presence_port = c.presence_port;
        if (!c.note.empty()) existing->note = c.note;
        existing->last_seen = std::max(existing->last_seen, c.last_seen);
        existing->favorite = existing->favorite || c.favorite;
        existing->trusted = existing->trusted || c.trusted;
        saveContacts();
        return *existing;
    }
    Contact copy = c;
    if (copy.added == 0) copy.added = nowSec();
    if (copy.last_seen == 0) copy.last_seen = nowSec();
    contacts.push_back(copy);
    saveContacts();
    return contacts.back();
}

bool Store::removeContact(const std::string& guid) {
    auto it = std::remove_if(contacts.begin(), contacts.end(), [&](const Contact& c) { return c.guid == guid; });
    if (it == contacts.end()) return false;
    contacts.erase(it, contacts.end());
    saveContacts();
    return true;
}

std::string Store::exportContacts() const {
    Json root = Json::object();
    root.set("version", 1);
    root.set("exported", nowSec());
    Json arr = Json::array();
    for (const auto& c : contacts) arr.push(c.toJson());
    root.set("contacts", arr);
    return root.dump(2);
}

int Store::importContacts(const std::string& json, std::string* error) {
    std::string err;
    Json root = Json::parse(json, &err);
    if (!err.empty()) {
        if (error) *error = err;
        return 0;
    }
    const Json* list = nullptr;
    if (root.isArray()) list = &root;
    else if (root.has("contacts")) list = &root["contacts"];
    if (!list) {
        if (error) *error = "no contacts array";
        return 0;
    }
    int added = 0;
    for (const auto& e : list->elements()) {
        Contact c = Contact::fromJson(e);
        if (c.guid.empty() || c.guid == active_guid) continue;
        if (!findContact(c.guid)) ++added;
        upsertContact(c);
    }
    return added;
}

void Store::appendMessage(const ChatMessage& m) {
    auto& thread = history[m.to];
    thread.push_back(m);
    if (thread.size() > 500) thread.erase(thread.begin(), thread.begin() + (thread.size() - 500));
    saveHistory();
}

std::string Store::dir() const { return dataDir(); }
std::string Store::accountsPath() const { return joinPath(dir(), "accounts.json"); }
std::string Store::contactsPath() const { return joinPath(dir(), "contacts.json"); }
std::string Store::settingsPath() const { return joinPath(dir(), "settings.json"); }
std::string Store::historyPath() const { return joinPath(dir(), "history.json"); }

}  // namespace vc
