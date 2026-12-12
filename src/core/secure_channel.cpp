#include "secure_channel.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

#include "monocypher.h"

namespace vc::crypto {
namespace {
constexpr uint8_t kMagic[4] = {'V','C','S','E'};
constexpr uint8_t kVersion = 1;
constexpr size_t kHeaderSize = 13;
void fail(std::string* error, const char* message) { if (error) *error = message; }
void put64(uint8_t* p, uint64_t v) {
    for (unsigned i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (i * 8));
}
uint64_t get64(const uint8_t* p) {
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v |= static_cast<uint64_t>(p[i]) << (i * 8);
    return v;
}
}

SecureChannel::SecureChannel(const Key32& tx, const Key32& rx, std::string context)
    : tx_key_(tx), rx_key_(rx), context_(std::move(context)),
      ready_(!context_.empty() && context_.size() <= 1024) {
    if (!ready_) {
        crypto_wipe(tx_key_.data(), tx_key_.size());
        crypto_wipe(rx_key_.data(), rx_key_.size());
    }
}

SecureChannel::~SecureChannel() {
    std::lock_guard<std::mutex> lock(mutex_);
    crypto_wipe(tx_key_.data(), tx_key_.size());
    crypto_wipe(rx_key_.data(), rx_key_.size());
    context_.clear();
    ready_ = false;
}

bool SecureChannel::ready() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return ready_;
}

std::vector<uint8_t> SecureChannel::seal(const std::vector<uint8_t>& plaintext,
                                         std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_ || next_tx_sequence_ == 0 ||
        next_tx_sequence_ == std::numeric_limits<uint64_t>::max()) {
        fail(error, "secure channel is unavailable or sequence space exhausted");
        return {};
    }
    std::vector<uint8_t> header(kHeaderSize);
    std::copy(kMagic, kMagic + 4, header.begin());
    header[4] = kVersion;
    put64(header.data() + 5, next_tx_sequence_);
    std::vector<uint8_t> aad = header;
    aad.insert(aad.end(), context_.begin(), context_.end());
    auto ciphertext = encrypt(tx_key_, plaintext, aad, error);
    if (ciphertext.empty() && !plaintext.empty()) return {};
    std::vector<uint8_t> envelope;
    envelope.reserve(header.size() + ciphertext.size());
    envelope.insert(envelope.end(), header.begin(), header.end());
    envelope.insert(envelope.end(), ciphertext.begin(), ciphertext.end());
    ++next_tx_sequence_;
    if (error) error->clear();
    return envelope;
}

bool SecureChannel::seenOrTooOld(uint64_t sequence) const {
    if (sequence == 0) return true;
    if (highest_rx_sequence_ == 0 || sequence > highest_rx_sequence_) return false;
    const uint64_t delta = highest_rx_sequence_ - sequence;
    return delta >= 64 || ((replay_bitmap_ >> delta) & 1u) != 0;
}

void SecureChannel::markReceived(uint64_t sequence) {
    if (highest_rx_sequence_ == 0) {
        highest_rx_sequence_ = sequence;
        replay_bitmap_ = 1;
    } else if (sequence > highest_rx_sequence_) {
        const uint64_t delta = sequence - highest_rx_sequence_;
        replay_bitmap_ = delta >= 64 ? 1 : ((replay_bitmap_ << delta) | 1u);
        highest_rx_sequence_ = sequence;
    } else {
        replay_bitmap_ |= uint64_t{1} << (highest_rx_sequence_ - sequence);
    }
}

bool SecureChannel::open(const std::vector<uint8_t>& envelope,
                         std::vector<uint8_t>& plaintext, std::string* error) {
    plaintext.clear();
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_ || envelope.size() < kHeaderSize + 40 ||
        !std::equal(kMagic, kMagic + 4, envelope.begin()) ||
        envelope[4] != kVersion) {
        fail(error, "invalid secure envelope or unavailable channel");
        return false;
    }
    const uint64_t sequence = get64(envelope.data() + 5);
    if (seenOrTooOld(sequence)) {
        fail(error, "replayed or stale secure envelope");
        return false;
    }
    std::vector<uint8_t> aad(envelope.begin(), envelope.begin() + kHeaderSize);
    aad.insert(aad.end(), context_.begin(), context_.end());
    std::vector<uint8_t> packet(envelope.begin() + kHeaderSize, envelope.end());
    if (!decrypt(rx_key_, packet, aad, plaintext, error)) return false;
    markReceived(sequence);
    if (error) error->clear();
    return true;
}

} // namespace vc::crypto
