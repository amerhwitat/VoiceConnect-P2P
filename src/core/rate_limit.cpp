// VoiceConnect P2P - token-bucket rate limiter implementation.
#include "rate_limit.h"

#include <algorithm>

namespace vc {

RateLimiter::RateLimiter(Limits limits) : limits_(limits) {
    // A bucket with burst < 1 could never admit a single request.
    if (limits_.burst < 1.0) limits_.burst = 1.0;
    if (limits_.refill_per_sec < 0.0) limits_.refill_per_sec = 0.0;
    if (limits_.max_keys == 0) limits_.max_keys = 1;
}

void RateLimiter::refillLocked(Bucket& b, uint64_t now_ms) const {
    // Clock regression (now < last): keep the balance, do not go backwards.
    if (now_ms <= b.last_ms) return;
    const double elapsed_s = static_cast<double>(now_ms - b.last_ms) / 1000.0;
    b.tokens = std::min(limits_.burst,
                        b.tokens + elapsed_s * limits_.refill_per_sec);
    b.last_ms = now_ms;
}

void RateLimiter::evictLocked() {
    while (buckets_.size() >= limits_.max_keys) {
        auto oldest = buckets_.begin();
        for (auto it = buckets_.begin(); it != buckets_.end(); ++it)
            if (it->second.last_seen < oldest->second.last_seen) oldest = it;
        buckets_.erase(oldest);
    }
}

bool RateLimiter::allow(const std::string& key, uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = buckets_.find(key);
    if (it == buckets_.end()) {
        // Make room first so the new bucket can never be the eviction victim.
        evictLocked();
        Bucket b;
        b.tokens = limits_.burst;
        b.last_ms = now_ms;
        b.last_seen = now_ms;
        it = buckets_.emplace(key, b).first;
    }
    Bucket& b = it->second;
    refillLocked(b, now_ms);
    b.last_seen = now_ms;
    if (b.tokens >= 1.0) {
        b.tokens -= 1.0;
        ++b.allowed;
        return true;
    }
    ++b.denied;
    return false;
}

uint64_t RateLimiter::allowedCount(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = buckets_.find(key);
    return it == buckets_.end() ? 0 : it->second.allowed;
}

uint64_t RateLimiter::deniedCount(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = buckets_.find(key);
    return it == buckets_.end() ? 0 : it->second.denied;
}

double RateLimiter::tokens(const std::string& key, uint64_t now_ms) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = buckets_.find(key);
    if (it == buckets_.end()) return limits_.burst;
    Bucket copy = it->second;
    refillLocked(copy, now_ms);
    return copy.tokens;
}

size_t RateLimiter::trackedKeys() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return buckets_.size();
}

void RateLimiter::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    buckets_.clear();
}

}  // namespace vc
