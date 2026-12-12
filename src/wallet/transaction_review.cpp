#include "transaction_review.hpp"

#include <cctype>
#include <sstream>

namespace voiceconnect::wallet {
namespace {
bool nonempty(const std::string& value) { return !value.empty(); }

bool decimal_string(const std::string& value, bool allow_zero) {
    if (value.empty()) return false;
    bool dot = false;
    bool digit = false;
    bool nonzero = false;
    std::size_t fractional = 0;
    for (char c : value) {
        if (c == '.' && !dot) { dot = true; continue; }
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        digit = true;
        if (dot) ++fractional;
        if (c != '0') nonzero = true;
    }
    if (!digit || (dot && fractional == 0)) return false;
    return allow_zero || nonzero;
}
} // namespace

ReviewResult review_transfer(const TransferDraft& d, std::int64_t now_unix) {
    ReviewResult r;
    const auto require = [&r](bool ok, const char* message) {
        if (!ok) r.errors.emplace_back(message);
    };
    require(nonempty(d.chain_id), "Blockchain/network identifier is missing.");
    require(nonempty(d.network_name), "Network name is missing.");
    require(nonempty(d.from_address), "Sender address is missing.");
    require(nonempty(d.to_address), "Recipient address is missing.");
    require(nonempty(d.asset_id), "Canonical asset identifier is missing.");
    require(nonempty(d.asset_symbol), "Asset symbol is missing.");
    require(decimal_string(d.amount, false), "Amount must be a positive plain decimal string.");
    require(decimal_string(d.fee_amount, true), "Network fee must be a non-negative plain decimal string.");
    require(nonempty(d.fee_asset), "Fee asset is missing.");
    require(decimal_string(d.estimated_total_debit, false), "Estimated total debit must be a positive plain decimal string.");
    require(nonempty(d.quote_id), "A transaction/fee quote identifier is required.");
    require(d.quote_expires_at_unix > now_unix, "Transaction quote has expired or has no expiry.");
    require(d.simulation_succeeded, "A successful transaction simulation/preflight is required.");
    require(d.recipient_verified, "Recipient/network/address validation has not been confirmed.");
    if (d.high_risk_contract_call)
        r.errors.emplace_back("High-risk contract interaction requires a separate, explicit risk acknowledgement.");
    r.valid = r.errors.empty();

    std::ostringstream out;
    out << (r.valid ? "REVIEW ONLY — READY FOR EXPLICIT USER APPROVAL\n"
                    : "REVIEW ONLY — DO NOT SIGN OR SEND\n")
        << d.amount << " " << d.asset_symbol << " on " << d.network_name
        << " (" << d.chain_id << ")\n"
        << "From: " << d.from_address << "\n"
        << "To: " << d.to_address << "\n"
        << "Network fee: " << d.fee_amount << " " << d.fee_asset << "\n"
        << "Estimated total debit: " << d.estimated_total_debit << "\n"
        << "Quote: " << d.quote_id << " (expires " << d.quote_expires_at_unix << ")\n"
        << "This review does not authorize signing or broadcasting.";
    for (const auto& warning : d.warnings) out << "\nWarning: " << warning;
    for (const auto& error : r.errors) out << "\nBLOCKER: " << error;
    r.summary = out.str();
    return r;
}
} // namespace voiceconnect::wallet
