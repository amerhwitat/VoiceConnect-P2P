// VoiceConnect P2P - per-key token-bucket admission control with audit
// counters.
//
// Used to rate-limit trust-sensitive requests (contact/peer requests,
// rendezvous lookups, TURN credential issuance) so a single peer cannot
// flood the local user or the signalling service. Time is caller-supplied
// for deterministic tests; no wall clock is read inside the module.
//
// Memory is bounded: when more than Limits::max_keys distinct keys are
// tracked, the least recently used key is evicted.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

namespace vc {

class RateLimiter {
public:
    struct Limits {
        double burst = 10.0;           // tokens available after idle
        double refill_per_sec = 1.0;   // sustained refill rate
        size_t max_keys = 4096;        // LRU memory bound
    };

    explicit RateLimiter(Limits limits);

    // Consumes one token for key at now_ms. Returns true when admitted,
    // false when denied (audit counters record both outcomes).
    bool allow(const std::string& key, uint64_t now_ms);

    uint64_t allowedCount(const std::string& key) const;
    uint64_t deniedCount(const std::string& key) const;
    // Current token balance for key at now_ms (does not consume).
    double tokens(const std::string& key, uint64_t now_ms) const;
    size_t trackedKeys() const;
    void clear();

private:
    struct Bucket {
        double tokens = 0.0;
        uint64_t last_ms = 0;
        uint64_t last_seen = 0;
        uint64_t allowed = 0;
        uint64_t denied = 0;
    };

    // Refills b.tokens for elapsed time; must hold mutex_.
    void refillLocked(Bucket& b, uint64_t now_ms) const;
    // Evicts least-recently-used keys until one slot is free. Must be called
    // BEFORE inserting a new key: evicting afterwards could erase the bucket
    // the caller is about to use when last_seen values tie, invalidating the
    // caller's iterator.
    void evictLocked();

    mutable std::mutex mutex_;
    Limits limits_;
    std::map<std::string, Bucket> buckets_;
};

}  // namespace vc
