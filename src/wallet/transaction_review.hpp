#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace voiceconnect::wallet {

// A public, non-secret description of a proposed transaction. This object must
// never contain a seed phrase, private key, keystore password or signing token.
struct TransferDraft {
    std::string chain_id;          // CAIP-2 where available, e.g. eip155:1
    std::string network_name;
    std::string from_address;
    std::string to_address;
    std::string asset_id;          // CAIP-19 where available
    std::string asset_symbol;
    std::string amount;            // decimal string; never floating point
    std::string fee_amount;        // decimal string in fee_asset
    std::string fee_asset;
    std::string estimated_total_debit;
    std::string quote_id;
    std::int64_t quote_expires_at_unix = 0;
    bool simulation_succeeded = false;
    bool recipient_verified = false;
    bool high_risk_contract_call = false;
    std::vector<std::string> warnings;
};

struct ReviewResult {
    bool valid = false;
    std::vector<std::string> errors;
    std::string summary;
};

// Validates the information required for a human-readable, pre-signing review.
// It deliberately does not sign, broadcast, fetch balances, or infer ownership.
ReviewResult review_transfer(const TransferDraft& draft, std::int64_t now_unix);

} // namespace voiceconnect::wallet
