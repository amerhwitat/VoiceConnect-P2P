#include <cstdio>
#include <cstdlib>
#include <string>

#include "store.h"
#include "util.h"

using namespace vc;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

int main() {
    const std::string sourceDir = "/tmp/vc-backup-source";
    const std::string targetDir = "/tmp/vc-backup-target";
    const std::string backupPath = "/tmp/voiceconnect-test-backup.json";
    const std::string corruptPath = "/tmp/voiceconnect-test-backup-corrupt.json";
    std::system(("rm -rf " + sourceDir + " " + targetDir).c_str());
    std::remove(backupPath.c_str());
    std::remove(corruptPath.c_str());

    setDataDir(sourceDir);
    Store source;
    std::string error;
    CHECK(source.load(&error));
    Account& account = source.createAccount("Backup User", "iVBORw0KGgoAAA-avatar-data");
    const std::string activeGuid = account.guid;
    source.settings.voice_port = 45555;
    source.settings.proxy_user = "private-user";
    source.settings.proxy_pass = "private-password";
    CHECK(source.saveSettings());

    Contact contact;
    contact.guid = makeGuid();
    contact.nickname = "Avatar Contact";
    contact.avatar_b64 = "contact-avatar-base64";
    contact.favorite = true;
    source.upsertContact(contact);

    ChatMessage message;
    message.from_guid = activeGuid;
    message.from_nick = "Backup User";
    message.to = "global";
    message.text = "backup round trip";
    message.ts = nowSec();
    message.outgoing = true;
    source.appendMessage(message);

    CHECK(source.exportBackup(backupPath, &error));
    std::string exported;
    CHECK(readFile(backupPath, exported));
    Json bundle = Json::parse(exported, &error);
    CHECK(error.empty());
    CHECK(bundle.getString("format") == "voiceconnect-p2p-backup");
    CHECK(bundle.getInt("version") == 1);
    CHECK(bundle["settings"].getString("proxy_user").empty());
    CHECK(bundle["settings"].getString("proxy_pass").empty());

    setDataDir(targetDir);
    Store target;
    CHECK(target.load(&error));
    target.settings.proxy_user = "device-user";
    target.settings.proxy_pass = "device-password";
    CHECK(target.restoreBackup(backupPath, false, &error));
    CHECK(target.active_guid == activeGuid);
    CHECK(target.activeAccount() != nullptr);
    if (target.activeAccount()) {
        CHECK(target.activeAccount()->nickname == "Backup User");
        CHECK(target.activeAccount()->avatar_b64 == "iVBORw0KGgoAAA-avatar-data");
    }
    CHECK(target.settings.voice_port == 45555);
    CHECK(target.settings.proxy_user == "device-user");
    CHECK(target.settings.proxy_pass == "device-password");
    CHECK(target.contacts.size() == 1);
    if (!target.contacts.empty()) {
        CHECK(target.contacts[0].nickname == "Avatar Contact");
        CHECK(target.contacts[0].avatar_b64 == "contact-avatar-base64");
    }
    CHECK(target.history.count("global") == 1);
    if (target.history.count("global")) {
        CHECK(target.history["global"].size() == 1);
        CHECK(target.history["global"][0].text == "backup round trip");
    }

    // An unsupported or corrupt backup must not mutate already restored data.
    CHECK(writeFileAtomic(corruptPath, "{ definitely not JSON"));
    CHECK(!target.restoreBackup(corruptPath, false, &error));
    CHECK(target.active_guid == activeGuid);
    CHECK(target.contacts.size() == 1);
    CHECK(target.history["global"].size() == 1);

    if (failures == 0) {
        std::puts("ALL BACKUP/RESTORE TESTS PASSED");
        return 0;
    }
    std::printf("%d BACKUP/RESTORE TESTS FAILED\n", failures);
    return 1;
}
