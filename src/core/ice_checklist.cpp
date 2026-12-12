#include "ice_checklist.h"
#include <algorithm>
#include <set>

namespace vc {
namespace {
bool usable(const IceCandidate& c) {
    return !c.address.empty() && c.port != 0 && c.priority != 0;
}
std::string pairId(const IceCandidate& a, const IceCandidate& b) {
    return a.foundation + "|" + a.address + ":" + std::to_string(a.port) + "|" +
           b.foundation + "|" + b.address + ":" + std::to_string(b.port);
}
}
IceChecklist::IceChecklist(IceRole role) : role_(role) {}
uint64_t IceChecklist::pairPriority(uint32_t controlling, uint32_t controlled) {
    const uint64_t g = controlling;
    const uint64_t d = controlled;
    const uint64_t minimum = std::min(g, d);
    const uint64_t maximum = std::max(g, d);
    return (minimum << 32) + (maximum << 1) + (g > d ? 1u : 0u);
}
bool IceChecklist::addCandidates(const std::vector<IceCandidate>& local,
                                 const std::vector<IceCandidate>& remote) {
    bool added = false;
    for (const auto& l : local) {
        if (!usable(l)) continue;
        for (const auto& r : remote) {
            if (!usable(r) || l.ipv6 != r.ipv6) continue;
            IceCandidatePair pair;
            pair.id = pairId(l, r);
            if (std::any_of(pairs_.begin(), pairs_.end(), [&](const auto& p) { return p.id == pair.id; }))
                continue;
            pair.local = l;
            pair.remote = r;
            const uint32_t controlling = role_ == IceRole::Controlling ? l.priority : r.priority;
            const uint32_t controlled = role_ == IceRole::Controlling ? r.priority : l.priority;
            pair.priority = pairPriority(controlling, controlled);
            pairs_.push_back(std::move(pair));
            added = true;
        }
    }
    std::stable_sort(pairs_.begin(), pairs_.end(), [](const auto& a, const auto& b) {
        return a.priority > b.priority;
    });
    return added;
}
void IceChecklist::start(int64_t now) {
    (void)now;
    std::set<std::string> foundations;
    for (auto& pair : pairs_) {
        const std::string key = pair.local.foundation + "|" + pair.remote.foundation;
        if (foundations.insert(key).second && pair.state == IcePairState::Frozen)
            pair.state = IcePairState::Waiting;
    }
}
IceCandidatePair* IceChecklist::findMutable(const std::string& id) {
    auto it = std::find_if(pairs_.begin(), pairs_.end(), [&](const auto& p) { return p.id == id; });
    return it == pairs_.end() ? nullptr : &*it;
}
std::optional<IceCandidatePair> IceChecklist::takeNextCheck(int64_t now) {
    auto it = std::find_if(pairs_.begin(), pairs_.end(), [](const auto& p) {
        return p.state == IcePairState::Waiting;
    });
    if (it == pairs_.end()) return std::nullopt;
    it->state = IcePairState::InProgress;
    it->last_check_at_ms = now;
    ++it->checks_sent;
    return *it;
}
void IceChecklist::unfreezeNext(const IceCandidatePair& failed) {
    const std::string key = failed.local.foundation + "|" + failed.remote.foundation;
    auto it = std::find_if(pairs_.begin(), pairs_.end(), [&](const auto& p) {
        return p.state == IcePairState::Frozen &&
               p.local.foundation + "|" + p.remote.foundation == key;
    });
    if (it != pairs_.end()) it->state = IcePairState::Waiting;
}
bool IceChecklist::onCheckSucceeded(const std::string& id, int64_t now, bool peerNominated) {
    auto* pair = findMutable(id);
    if (!pair || pair->state != IcePairState::InProgress) return false;
    pair->state = IcePairState::Succeeded;
    pair->last_consent_at_ms = now;
    if (role_ == IceRole::Controlled && peerNominated) pair->nominated = true;
    unfreezeNext(*pair);
    return true;
}
bool IceChecklist::onCheckFailed(const std::string& id, int64_t now) {
    auto* pair = findMutable(id);
    if (!pair || pair->state != IcePairState::InProgress) return false;
    pair->state = IcePairState::Failed;
    pair->last_check_at_ms = now;
    ++pair->checks_failed;
    unfreezeNext(*pair);
    return true;
}
bool IceChecklist::nominate(const std::string& id, int64_t now) {
    auto* pair = findMutable(id);
    if (role_ != IceRole::Controlling || !pair || pair->state != IcePairState::Succeeded)
        return false;
    for (auto& other : pairs_) other.nominated = false;
    pair->nominated = true;
    pair->last_consent_at_ms = now;
    return true;
}
bool IceChecklist::refreshConsent(const std::string& id, int64_t now) {
    auto* pair = findMutable(id);
    if (!pair || pair->state != IcePairState::Succeeded || !pair->nominated) return false;
    pair->last_consent_at_ms = now;
    return true;
}
size_t IceChecklist::expireChecks(int64_t now, int64_t timeout) {
    if (timeout <= 0) return 0;
    size_t count = 0;
    for (auto& pair : pairs_) {
        if (pair.state == IcePairState::InProgress && now - pair.last_check_at_ms >= timeout) {
            pair.state = IcePairState::Failed;
            ++pair.checks_failed;
            ++count;
            unfreezeNext(pair);
        }
    }
    return count;
}
size_t IceChecklist::expireConsent(int64_t now, int64_t timeout) {
    if (timeout <= 0) return 0;
    size_t count = 0;
    for (auto& pair : pairs_) {
        if (pair.nominated && pair.state == IcePairState::Succeeded &&
            now - pair.last_consent_at_ms >= timeout) {
            pair.nominated = false;
            pair.state = IcePairState::Failed;
            ++count;
        }
    }
    return count;
}
std::optional<IceCandidatePair> IceChecklist::selectedPair() const {
    auto it = std::find_if(pairs_.begin(), pairs_.end(), [](const auto& p) {
        return p.nominated && p.state == IcePairState::Succeeded;
    });
    if (it == pairs_.end()) return std::nullopt;
    return *it;
}
std::vector<IceCandidatePair> IceChecklist::pairs() const { return pairs_; }
bool IceChecklist::connected() const { return selectedPair().has_value(); }
} // namespace vc
