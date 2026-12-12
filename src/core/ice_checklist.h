// RFC 8445 candidate-pair checklist and nomination state.
// This module schedules/checks pair state; a STUN MESSAGE-INTEGRITY capable
// socket adapter must drive onCheckSucceeded/onCheckFailed before it can
// represent a real network connection.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "ice.h"

namespace vc {
enum class IcePairState { Frozen, Waiting, InProgress, Succeeded, Failed };
enum class IceRole { Controlling, Controlled };

struct IceCandidatePair {
    std::string id;
    IceCandidate local;
    IceCandidate remote;
    uint64_t priority = 0;
    IcePairState state = IcePairState::Frozen;
    bool nominated = false;
    uint32_t checks_sent = 0;
    uint32_t checks_failed = 0;
    int64_t last_check_at_ms = 0;
    int64_t last_consent_at_ms = 0;
};

class IceChecklist {
public:
    explicit IceChecklist(IceRole role = IceRole::Controlling);
    bool addCandidates(const std::vector<IceCandidate>& local,
                       const std::vector<IceCandidate>& remote);
    void start(int64_t now_ms);
    std::optional<IceCandidatePair> takeNextCheck(int64_t now_ms);
    bool onCheckSucceeded(const std::string& pair_id, int64_t now_ms,
                          bool peer_nominated = false);
    bool onCheckFailed(const std::string& pair_id, int64_t now_ms);
    bool nominate(const std::string& pair_id, int64_t now_ms);
    bool refreshConsent(const std::string& pair_id, int64_t now_ms);
    size_t expireChecks(int64_t now_ms, int64_t timeout_ms);
    size_t expireConsent(int64_t now_ms, int64_t consent_timeout_ms);
    std::optional<IceCandidatePair> selectedPair() const;
    std::vector<IceCandidatePair> pairs() const;
    bool connected() const;
    IceRole role() const { return role_; }

    static uint64_t pairPriority(uint32_t controlling_priority,
                                 uint32_t controlled_priority);
private:
    IceCandidatePair* findMutable(const std::string& id);
    void unfreezeNext(const IceCandidatePair& failed);
    IceRole role_;
    std::vector<IceCandidatePair> pairs_;
};
} // namespace vc
