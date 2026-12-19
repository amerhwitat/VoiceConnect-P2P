// Rate limiter tests: burst/refill arithmetic, key isolation, audit
// counters, clock regression and LRU memory bounds. Time is injected.
#include <cstdio>
#include <string>

#include "rate_limit.h"

using namespace vc;

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);       \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

static void testBurstThenDeny() {
    RateLimiter::Limits lim;
    lim.burst = 3;
    lim.refill_per_sec = 1;
    RateLimiter r(lim);
    CHECK(r.allow("k", 1000));
    CHECK(r.allow("k", 1000));
    CHECK(r.allow("k", 1000));
    CHECK(!r.allow("k", 1000));  // burst exhausted
    CHECK(!r.allow("k", 1000));
    CHECK(r.allowedCount("k") == 3);
    CHECK(r.deniedCount("k") == 2);
}

static void testRefill() {
    RateLimiter::Limits lim;
    lim.burst = 2;
    lim.refill_per_sec = 1;  // 1 token per second
    RateLimiter r(lim);
    CHECK(r.allow("k", 0));
    CHECK(r.allow("k", 0));
    CHECK(!r.allow("k", 0));
    // Half a second is not a whole token.
    CHECK(!r.allow("k", 500));
    // A full second refills exactly one token.
    CHECK(r.allow("k", 1000));
    CHECK(!r.allow("k", 1000));
    // Long idle refills up to the burst cap only.
    CHECK(r.allow("k", 100000));
    CHECK(r.allow("k", 100000));
    CHECK(!r.allow("k", 100000));
}

static void testKeyIsolation() {
    RateLimiter::Limits lim;
    lim.burst = 1;
    lim.refill_per_sec = 0;
    RateLimiter r(lim);
    CHECK(r.allow("a", 1000));
    CHECK(!r.allow("a", 1000));
    // Exhausting one key must not affect another.
    CHECK(r.allow("b", 1000));
    CHECK(!r.allow("b", 1000));
    CHECK(r.allowedCount("a") == 1);
    CHECK(r.allowedCount("b") == 1);
    CHECK(r.deniedCount("a") == 1);
    // Unknown keys report zero audit counters.
    CHECK(r.allowedCount("ghost") == 0);
    CHECK(r.deniedCount("ghost") == 0);
}

static void testClockRegression() {
    RateLimiter::Limits lim;
    lim.burst = 2;
    lim.refill_per_sec = 10;
    RateLimiter r(lim);
    CHECK(r.allow("k", 5000));
    CHECK(r.allow("k", 5000));
    CHECK(!r.allow("k", 5000));
    // Time jumps backwards: no tokens are invented, no negative balance.
    CHECK(!r.allow("k", 1000));
    CHECK(r.tokens("k", 1000) >= 0.0);
    // Moving forward again refills from the stored position.
    CHECK(r.allow("k", 5100));
}

static void testLruBound() {
    RateLimiter::Limits lim;
    lim.burst = 5;
    lim.refill_per_sec = 0;
    lim.max_keys = 2;
    RateLimiter r(lim);
    CHECK(r.allow("a", 1000));
    CHECK(r.allow("b", 2000));
    CHECK(r.trackedKeys() == 2);
    // Inserting a third key evicts the least recently used ("a").
    CHECK(r.allow("c", 3000));
    CHECK(r.trackedKeys() == 2);
    // "a" was evicted: its audit history is gone and it gets a fresh bucket.
    CHECK(r.allowedCount("a") == 0);
    CHECK(r.allow("a", 3000));
    CHECK(r.allowedCount("a") == 1);
    // "c" (most recent) survived.
    CHECK(r.allowedCount("c") == 1);
    CHECK(r.trackedKeys() == 2);
}

static void testTokensViewAndClear() {
    RateLimiter::Limits lim;
    lim.burst = 4;
    lim.refill_per_sec = 1;
    RateLimiter r(lim);
    // Unknown key reports the full burst without creating a bucket.
    CHECK(r.tokens("fresh", 0) == 4.0);
    CHECK(r.trackedKeys() == 0);
    CHECK(r.allow("k", 0));
    CHECK(r.allow("k", 0));
    const double mid = r.tokens("k", 0);
    CHECK(mid > 1.9 && mid < 2.1);  // 4 - 2 consumed
    // tokens() does not consume.
    CHECK(r.tokens("k", 0) == mid);
    r.clear();
    CHECK(r.trackedKeys() == 0);
    CHECK(r.allowedCount("k") == 0);
}

static void testSanitizedLimits() {
    // Degenerate limits must still admit at least one request per burst.
    RateLimiter::Limits lim;
    lim.burst = 0.0;  // clamped to 1
    lim.refill_per_sec = -5;  // clamped to 0
    lim.max_keys = 0;  // clamped to 1
    RateLimiter r(lim);
    CHECK(r.allow("k", 1000));
    CHECK(!r.allow("k", 1000));
    CHECK(r.trackedKeys() == 1);
    r.allow("other", 2000);
    CHECK(r.trackedKeys() == 1);  // LRU cap held
}

int main() {
    testBurstThenDeny();
    testRefill();
    testKeyIsolation();
    testClockRegression();
    testLruBound();
    testTokensViewAndClear();
    testSanitizedLimits();
    if (g_failures == 0) {
        std::printf("ALL RATE LIMIT TESTS PASSED\n");
        return 0;
    }
    std::printf("%d FAILURES\n", g_failures);
    return 1;
}
