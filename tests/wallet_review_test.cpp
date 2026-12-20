#include "transaction_review.hpp"

#include <cassert>

using voiceconnect::wallet::TransferDraft;
using voiceconnect::wallet::review_transfer;

int main() {
    TransferDraft d;
    d.chain_id = "eip155:1";
    d.network_name = "Ethereum Mainnet";
    d.from_address = "0x1111111111111111111111111111111111111111";
    d.to_address = "0x2222222222222222222222222222222222222222";
    d.asset_id = "eip155:1/erc20:0x3333333333333333333333333333333333333333";
    d.asset_symbol = "USDC";
    d.amount = "12.50";
    d.fee_amount = "0.00042";
    d.fee_asset = "ETH";
    d.estimated_total_debit = "12.50";
    d.quote_id = "quote-test-1";
    d.quote_expires_at_unix = 2000;
    d.simulation_succeeded = true;
    d.recipient_verified = true;

    auto ok = review_transfer(d, 1000);
    assert(ok.valid);
    assert(ok.summary.find("DO NOT SIGN") == std::string::npos);
    assert(ok.summary.find("12.50 USDC") != std::string::npos);

    d.amount = "1e3";
    assert(!review_transfer(d, 1000).valid);
    d.amount = "0";
    assert(!review_transfer(d, 1000).valid);
    d.amount = "1.0";
    d.quote_expires_at_unix = 999;
    assert(!review_transfer(d, 1000).valid);
    d.quote_expires_at_unix = 2000;
    d.simulation_succeeded = false;
    assert(!review_transfer(d, 1000).valid);
    return 0;
}
