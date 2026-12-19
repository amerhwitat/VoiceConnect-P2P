// Group call roster tests: admission, consent, moderation, host migration,
// pending expiry and capacity - all as a pure model with injected time.
#include <cstdio>
#include <string>

#include "group_call.h"

using namespace vc;

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);       \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

static void testCreateAndBasics() {
    GroupCall g;
    CHECK(!g.active());
    CHECK(g.requestJoin("x", 1) == JoinOutcome::RejectedNoSession);
    CHECK(!g.create("", 4, true, 100));  // empty host rejected
    CHECK(g.create("host", 4, true, 100));
    CHECK(g.active());
    CHECK(g.isOpen());
    CHECK(g.host() == "host");
    CHECK(g.size() == 1);
    CHECK(g.maxMembers() == 4);
    CHECK(g.isMember("host"));
    CHECK(!g.create("other", 4, true, 101));  // one session at a time
    // Host cannot join again.
    CHECK(g.requestJoin("host", 102) == JoinOutcome::RejectedDuplicate);
}

static void testOpenAdmission() {
    GroupCall g;
    CHECK(g.create("host", 3, true, 100));
    CHECK(g.requestJoin("a", 101) == JoinOutcome::Admitted);
    CHECK(g.requestJoin("b", 102) == JoinOutcome::Admitted);
    CHECK(g.size() == 3);
    // Capacity reached.
    CHECK(g.requestJoin("c", 103) == JoinOutcome::RejectedFull);
    CHECK(!g.isMember("c"));
    // Duplicate join rejected.
    CHECK(g.requestJoin("a", 104) == JoinOutcome::RejectedDuplicate);
    CHECK(g.size() == 3);
}

static void testClosedConsentFlow() {
    GroupCall g;
    CHECK(g.create("host", 4, false, 100));
    CHECK(!g.isOpen());
    CHECK(g.requestJoin("a", 101) == JoinOutcome::PendingApproval);
    CHECK(g.size() == 1);  // not a member yet
    CHECK(g.pending().size() == 1);
    CHECK(g.pending()[0] == "a");
    // Duplicate pending request rejected.
    CHECK(g.requestJoin("a", 102) == JoinOutcome::RejectedDuplicate);
    // Neither the pending peer itself nor a non-host may approve/deny.
    CHECK(!g.approve("a", "a", 103));
    CHECK(!g.deny("a", "a"));
    // Host admits.
    CHECK(g.approve("host", "a", 104));
    CHECK(g.isMember("a"));
    CHECK(g.size() == 2);
    CHECK(g.pending().empty());
    // Host denies another request.
    CHECK(g.requestJoin("b", 105) == JoinOutcome::PendingApproval);
    CHECK(g.deny("host", "b"));
    CHECK(g.pending().empty());
    CHECK(!g.isMember("b"));
    // Denied peer may ask again.
    CHECK(g.requestJoin("b", 106) == JoinOutcome::PendingApproval);
    // Approving a non-pending peer fails.
    CHECK(!g.approve("host", "nobody", 107));
}

static void testCapacityInClosedSession() {
    GroupCall g;
    CHECK(g.create("host", 2, false, 100));
    CHECK(g.requestJoin("a", 101) == JoinOutcome::PendingApproval);
    CHECK(g.requestJoin("b", 102) == JoinOutcome::PendingApproval);
    CHECK(g.approve("host", "a", 103));
    // Roster now full (host + a); approval must fail rather than overflow.
    CHECK(!g.approve("host", "b", 104));
    CHECK(g.size() == 2);
    CHECK(g.pending().size() == 1);
}

static void testModeration() {
    GroupCall g;
    CHECK(g.create("host", 4, true, 100));
    CHECK(g.requestJoin("a", 101) == JoinOutcome::Admitted);
    // Host mutes a member.
    CHECK(g.setMuted("a", true, "host"));
    // Member mutes self.
    CHECK(g.setMuted("a", false, "a"));
    // An unrelated member may not mute someone else.
    CHECK(g.requestJoin("b", 102) == JoinOutcome::Admitted);
    CHECK(!g.setMuted("a", true, "b"));
    // Mute-all is host-only.
    CHECK(!g.muteAll(true, "b"));
    CHECK(g.muteAll(true, "host"));
    for (const auto& m : g.roster()) CHECK(m.muted);
    CHECK(g.muteAll(false, "host"));
    // Eviction is host-only; moderation never removes the host itself.
    CHECK(!g.evict("host", "host"));
    CHECK(!g.evict("b", "host"));
}

static void testEvictAndHostMigration() {
    GroupCall g;
    CHECK(g.create("host", 4, true, 100));
    CHECK(g.requestJoin("a", 101) == JoinOutcome::Admitted);
    CHECK(g.requestJoin("b", 102) == JoinOutcome::Admitted);
    // Non-host cannot evict.
    CHECK(!g.evict("b", "a"));
    // Host cannot evict itself.
    CHECK(!g.evict("host", "host"));
    CHECK(g.evict("host", "b"));
    CHECK(!g.isMember("b"));
    CHECK(g.size() == 2);
    // Host leaves: promotion to the longest-standing member ("a").
    CHECK(g.leave("host"));
    CHECK(g.host() == "a");
    CHECK(g.size() == 1);
    CHECK(g.roster()[0].host);
    // Last member leaving closes the session.
    CHECK(g.leave("a"));
    CHECK(!g.active());
    CHECK(g.host().empty());
    CHECK(g.requestJoin("x", 200) == JoinOutcome::RejectedNoSession);
    // Leaving a session you are not in fails.
    CHECK(g.create("h2", 4, true, 300));
    CHECK(!g.leave("ghost"));
}

static void testPendingExpiry() {
    GroupCall g;
    CHECK(g.create("host", 4, false, 1000));
    CHECK(g.requestJoin("a", 1010) == JoinOutcome::PendingApproval);
    CHECK(g.requestJoin("b", 1500) == JoinOutcome::PendingApproval);
    // Before the deadline nothing expires.
    CHECK(g.poll(1010 + GroupCall::kPendingTimeoutMs - 1) == 0);
    CHECK(g.pending().size() == 2);
    // At the deadline the first request expires.
    CHECK(g.poll(1010 + GroupCall::kPendingTimeoutMs) == 1);
    CHECK(g.pending().size() == 1);
    CHECK(g.pending()[0] == "b");
    CHECK(g.poll(1500 + GroupCall::kPendingTimeoutMs) == 1);
    CHECK(g.pending().empty());
}

static void testClose() {
    GroupCall g;
    CHECK(g.create("host", 4, true, 100));
    CHECK(g.close());
    CHECK(!g.active());
    CHECK(!g.close());  // idempotent-false
    CHECK(g.roster().empty());
}

static void testToStrings() {
    CHECK(std::string(toString(JoinOutcome::Admitted)) == "Admitted");
    CHECK(std::string(toString(JoinOutcome::PendingApproval)) == "PendingApproval");
    CHECK(std::string(toString(JoinOutcome::RejectedFull)) == "RejectedFull");
    CHECK(std::string(toString(JoinOutcome::RejectedClosed)) == "RejectedClosed");
    CHECK(std::string(toString(JoinOutcome::RejectedDuplicate)) == "RejectedDuplicate");
    CHECK(std::string(toString(JoinOutcome::RejectedNoSession)) == "RejectedNoSession");
}

int main() {
    testCreateAndBasics();
    testOpenAdmission();
    testClosedConsentFlow();
    testCapacityInClosedSession();
    testModeration();
    testEvictAndHostMigration();
    testPendingExpiry();
    testClose();
    testToStrings();
    if (g_failures == 0) {
        std::printf("ALL GROUP CALL TESTS PASSED\n");
        return 0;
    }
    std::printf("%d FAILURES\n", g_failures);
    return 1;
}
