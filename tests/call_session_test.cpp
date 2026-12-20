// Call lifecycle state machine tests: transition validation, deadlines and
// end reasons. No sockets, no timers - time is passed explicitly.
#include <cstdio>
#include <string>

#include "call_session.h"

using namespace vc;

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);       \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

static void testInitialState() {
    CallSession s;
    CHECK(s.state() == CallState::Idle);
    CHECK(s.reason() == CallEndReason::None);
    CHECK(s.peer().empty());
    CHECK(!s.isActive());
    CHECK(!s.isTerminal());
    CHECK(s.startedMs() == 0);
    CHECK(s.connectedMs() == 0);
    CHECK(s.endedMs() == 0);
    // Nothing to end or fail before an invite.
    CHECK(!s.end(CallEndReason::LocalHangup, 10));
    CHECK(!s.fail(CallEndReason::Failed, 10));
    CHECK(!s.poll(10));
    CHECK(!s.accept(10));
    CHECK(!s.markConnected(10));
}

static void testInviteAndIllegalMoves() {
    CallSession s;
    CHECK(!s.invite("", 100));  // empty peer rejected
    CHECK(s.state() == CallState::Idle);
    CHECK(s.invite("peer-a", 100));
    CHECK(s.state() == CallState::Inviting);
    CHECK(s.peer() == "peer-a");
    CHECK(s.startedMs() == 100);
    CHECK(s.isActive());
    // Second invite while active is rejected.
    CHECK(!s.invite("peer-b", 150));
    CHECK(s.peer() == "peer-a");
    // Connected cannot be reached before an answer/media.
    CHECK(s.state() != CallState::Connected);
    // Accept moves to Connecting.
    CHECK(s.accept(200));
    CHECK(s.state() == CallState::Connecting);
    CHECK(!s.accept(210));  // not from Connecting
}

static void testMediaConnect() {
    CallSession s;
    CHECK(s.invite("peer-a", 1000));
    // Media can arrive before an explicit accept (fast answer path).
    CHECK(s.markConnected(1100));
    CHECK(s.state() == CallState::Connected);
    CHECK(s.connectedMs() == 1100);
    CHECK(!s.markConnected(1200));  // idempotent once connected
    CHECK(s.state() == CallState::Connected);
    CHECK(!s.accept(1300));         // accept no longer valid
    CHECK(!s.poll(99999));          // no deadline while connected
    CHECK(s.state() == CallState::Connected);
}

static void testEndReasons() {
    CallSession s;
    CHECK(s.invite("peer-a", 100));
    CHECK(s.end(CallEndReason::LocalHangup, 200));
    CHECK(s.state() == CallState::Ended);
    CHECK(s.reason() == CallEndReason::LocalHangup);
    CHECK(s.endedMs() == 200);
    CHECK(!s.isActive());
    CHECK(s.isTerminal());
    // Terminal is terminal: no re-end, no accept, no media resurrection.
    CHECK(!s.end(CallEndReason::RemoteHangup, 300));
    CHECK(s.reason() == CallEndReason::LocalHangup);
    CHECK(!s.markConnected(300));
    CHECK(!s.poll(99999));
    // A new call may start from Ended.
    CHECK(s.invite("peer-b", 400));
    CHECK(s.state() == CallState::Inviting);
    CHECK(s.peer() == "peer-b");
    CHECK(s.connectedMs() == 0);
    CHECK(s.endedMs() == 0);
    // fail() defaults None -> Failed.
    CHECK(s.fail(CallEndReason::None, 500));
    CHECK(s.reason() == CallEndReason::Failed);
}

static void testTimeouts() {
    CallSession s;
    CHECK(s.invite("peer-a", 1000, 30000));
    // Before the deadline nothing happens.
    CHECK(!s.poll(30999));
    CHECK(s.state() == CallState::Inviting);
    // At the deadline the invite times out.
    CHECK(s.poll(31000));
    CHECK(s.state() == CallState::Ended);
    CHECK(s.reason() == CallEndReason::Timeout);
    // Accept arms the connect deadline.
    CallSession c;
    CHECK(c.invite("peer-a", 1000));
    CHECK(c.accept(2000));
    CHECK(!c.poll(2000 + CallSession::kConnectTimeoutMs - 1));
    CHECK(c.state() == CallState::Connecting);
    CHECK(c.poll(2000 + CallSession::kConnectTimeoutMs));
    CHECK(c.state() == CallState::Ended);
    CHECK(c.reason() == CallEndReason::Timeout);
    // Default invite timeout is used when timeout_ms == 0.
    CallSession d;
    CHECK(d.invite("peer-a", 0, 0));
    CHECK(!d.poll(CallSession::kInviteTimeoutMs - 1));
    CHECK(d.poll(CallSession::kInviteTimeoutMs));
    CHECK(d.reason() == CallEndReason::Timeout);
}

static void testToStrings() {
    CHECK(std::string(toString(CallState::Idle)) == "Idle");
    CHECK(std::string(toString(CallState::Inviting)) == "Inviting");
    CHECK(std::string(toString(CallState::Connecting)) == "Connecting");
    CHECK(std::string(toString(CallState::Connected)) == "Connected");
    CHECK(std::string(toString(CallState::Ended)) == "Ended");
    CHECK(std::string(toString(CallEndReason::None)) == "None");
    CHECK(std::string(toString(CallEndReason::LocalHangup)) == "LocalHangup");
    CHECK(std::string(toString(CallEndReason::RemoteHangup)) == "RemoteHangup");
    CHECK(std::string(toString(CallEndReason::Declined)) == "Declined");
    CHECK(std::string(toString(CallEndReason::Timeout)) == "Timeout");
    CHECK(std::string(toString(CallEndReason::Failed)) == "Failed");
    CHECK(std::string(toString(CallEndReason::Superseded)) == "Superseded");
}

int main() {
    testInitialState();
    testInviteAndIllegalMoves();
    testMediaConnect();
    testEndReasons();
    testTimeouts();
    testToStrings();
    if (g_failures == 0) {
        std::printf("ALL CALL SESSION TESTS PASSED\n");
        return 0;
    }
    std::printf("%d FAILURES\n", g_failures);
    return 1;
}
