#include "crypto.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <string>

#include "monocypher.h"
#include "monocypher-ed25519.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#elif defined(__APPLE__)
#include <stdlib.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace vc::crypto {
namespace {
constexpr size_t kHandshakeSize = 4 + 1 + 32 + 32 + 32 + 16 + 64;
constexpr size_t kNonceSize = 24;
constexpr size_t kMacSize = 16;
constexpr uint8_t kVersion = 1;
const uint8_t kMagic[4] = {'V','C','H','S'};
void fail(std::string* error, const char* message) { if (error) *error = message; }
bool allZero(const uint8_t* p, size_t n) {
    uint8_t v = 0;
    for (size_t i = 0; i < n; ++i) v |= p[i];
    return v == 0;
}
std::vector<uint8_t> signingBytes(const HandshakeMessage& m) {
    static const char domain[] = "VoiceConnect-P2P authenticated ephemeral handshake v1";
    std::vector<uint8_t> out(domain, domain + sizeof(domain) - 1);
    out.insert(out.end(), m.identity_public_key.begin(), m.identity_public_key.end());
    out.insert(out.end(), m.recipient_public_key.begin(), m.recipient_public_key.end());
    out.insert(out.end(), m.ephemeral_public_key.begin(), m.ephemeral_public_key.end());
    out.insert(out.end(), m.nonce.begin(), m.nonce.end());
    return out;
}
bool verifyHandshake(const HandshakeMessage& m) {
    const auto bytes = signingBytes(m);
    return crypto_ed25519_check(m.signature.data(), m.identity_public_key.data(),
                                bytes.data(), bytes.size()) == 0;
}
std::vector<uint8_t> transcript(const HandshakeMessage& initiator,
                                const HandshakeMessage& responder) {
    auto a = encodeHandshake(initiator);
    auto b = encodeHandshake(responder);
    std::vector<uint8_t> out;
    out.reserve(a.size() + b.size() + 24);
    static const char domain[] = "VoiceConnect-P2P session transcript v1";
    out.insert(out.end(), domain, domain + sizeof(domain) - 1);
    out.insert(out.end(), a.begin(), a.end());
    out.insert(out.end(), b.begin(), b.end());
    return out;
}
} // namespace

IdentityKeyPair::~IdentityKeyPair() { wipe(); }
void IdentityKeyPair::wipe() {
    crypto_wipe(public_key.data(), public_key.size());
    crypto_wipe(secret_key.data(), secret_key.size());
    ready = false;
}
EphemeralKeyPair::~EphemeralKeyPair() { wipe(); }
void EphemeralKeyPair::wipe() {
    crypto_wipe(public_key.data(), public_key.size());
    crypto_wipe(secret_key.data(), secret_key.size());
}
SessionKeys::~SessionKeys() { wipe(); }
void SessionKeys::wipe() {
    crypto_wipe(tx.data(), tx.size());
    crypto_wipe(rx.data(), rx.size());
    ready = false;
}

bool secureRandom(uint8_t* output, size_t size, std::string* error) {
    if ((!output && size != 0) || size > 1024 * 1024) {
        fail(error, "invalid random output buffer");
        return false;
    }
    if (size == 0) return true;
#if defined(_WIN32)
    if (BCryptGenRandom(nullptr, output, static_cast<ULONG>(size),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        fail(error, "BCryptGenRandom failed");
        return false;
    }
    return true;
#elif defined(__APPLE__)
    arc4random_buf(output, size);
    return true;
#else
    const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) { fail(error, "cannot open system random source"); return false; }
    size_t offset = 0;
    while (offset < size) {
        const ssize_t n = ::read(fd, output + offset, size - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            ::close(fd);
            fail(error, "system random source returned a short read");
            return false;
        }
        offset += static_cast<size_t>(n);
    }
    ::close(fd);
    return true;
#endif
}

bool generateIdentity(IdentityKeyPair& identity, std::string* error) {
    identity.wipe();
    Key32 seed{};
    if (!secureRandom(seed.data(), seed.size(), error)) return false;
    crypto_ed25519_key_pair(identity.secret_key.data(), identity.public_key.data(), seed.data());
    crypto_wipe(seed.data(), seed.size());
    identity.ready = !allZero(identity.public_key.data(), identity.public_key.size());
    if (!identity.ready) {
        identity.wipe();
        fail(error, "identity key generation failed");
        return false;
    }
    if (error) error->clear();
    return true;
}

bool createHandshake(const IdentityKeyPair& identity, const Key32& recipient,
                     EphemeralKeyPair& ephemeral, HandshakeMessage& message,
                     std::string* error) {
    if (!identity.ready || allZero(recipient.data(), recipient.size())) {
        fail(error, "identity or recipient key is invalid");
        return false;
    }
    ephemeral.wipe();
    message = HandshakeMessage{};
    if (!secureRandom(ephemeral.secret_key.data(), ephemeral.secret_key.size(), error) ||
        !secureRandom(message.nonce.data(), message.nonce.size(), error)) {
        ephemeral.wipe();
        return false;
    }
    crypto_x25519_public_key(ephemeral.public_key.data(), ephemeral.secret_key.data());
    message.identity_public_key = identity.public_key;
    message.recipient_public_key = recipient;
    message.ephemeral_public_key = ephemeral.public_key;
    const auto bytes = signingBytes(message);
    crypto_ed25519_sign(message.signature.data(), identity.secret_key.data(),
                        bytes.data(), bytes.size());
    if (error) error->clear();
    return true;
}

std::vector<uint8_t> encodeHandshake(const HandshakeMessage& m) {
    std::vector<uint8_t> out;
    out.reserve(kHandshakeSize);
    out.insert(out.end(), std::begin(kMagic), std::end(kMagic));
    out.push_back(kVersion);
    out.insert(out.end(), m.identity_public_key.begin(), m.identity_public_key.end());
    out.insert(out.end(), m.recipient_public_key.begin(), m.recipient_public_key.end());
    out.insert(out.end(), m.ephemeral_public_key.begin(), m.ephemeral_public_key.end());
    out.insert(out.end(), m.nonce.begin(), m.nonce.end());
    out.insert(out.end(), m.signature.begin(), m.signature.end());
    return out;
}

bool decodeHandshake(const uint8_t* data, size_t size, HandshakeMessage& m, std::string* error) {
    if (!data || size != kHandshakeSize || std::memcmp(data, kMagic, 4) != 0 || data[4] != kVersion) {
        fail(error, "invalid handshake framing or version");
        return false;
    }
    size_t off = 5;
    std::memcpy(m.identity_public_key.data(), data + off, 32); off += 32;
    std::memcpy(m.recipient_public_key.data(), data + off, 32); off += 32;
    std::memcpy(m.ephemeral_public_key.data(), data + off, 32); off += 32;
    std::memcpy(m.nonce.data(), data + off, 16); off += 16;
    std::memcpy(m.signature.data(), data + off, 64);
    if (!verifyHandshake(m)) {
        fail(error, "handshake signature verification failed");
        return false;
    }
    if (error) error->clear();
    return true;
}

bool deriveSessionKeys(const Key32& localIdentity, const EphemeralKeyPair& localEphemeral,
                       const HandshakeMessage& local, const HandshakeMessage& remote,
                       bool initiator, SessionKeys& keys, std::string* error) {
    keys.wipe();
    if (local.identity_public_key != localIdentity ||
        local.recipient_public_key != remote.identity_public_key ||
        remote.recipient_public_key != localIdentity ||
        local.ephemeral_public_key != localEphemeral.public_key ||
        !verifyHandshake(local) || !verifyHandshake(remote)) {
        fail(error, "handshake identity, recipient binding, or signature is invalid");
        return false;
    }
    Key32 shared{};
    crypto_x25519(shared.data(), localEphemeral.secret_key.data(), remote.ephemeral_public_key.data());
    if (allZero(shared.data(), shared.size())) {
        crypto_wipe(shared.data(), shared.size());
        fail(error, "X25519 produced an invalid all-zero shared secret");
        return false;
    }
    const auto tr = initiator ? transcript(local, remote) : transcript(remote, local);
    std::array<uint8_t, 64> salt{};
    crypto_sha512(salt.data(), tr.data(), tr.size());
    static const uint8_t info[] = "VoiceConnect-P2P X25519 session keys v1";
    std::array<uint8_t, 64> material{};
    crypto_sha512_hkdf(material.data(), material.size(), shared.data(), shared.size(),
                        salt.data(), salt.size(), info, sizeof(info) - 1);
    if (initiator) {
        std::copy(material.begin(), material.begin() + 32, keys.tx.begin());
        std::copy(material.begin() + 32, material.end(), keys.rx.begin());
    } else {
        std::copy(material.begin() + 32, material.end(), keys.tx.begin());
        std::copy(material.begin(), material.begin() + 32, keys.rx.begin());
    }
    keys.ready = true;
    crypto_wipe(shared.data(), shared.size());
    crypto_wipe(salt.data(), salt.size());
    crypto_wipe(material.data(), material.size());
    if (error) error->clear();
    return true;
}

std::vector<uint8_t> encrypt(const Key32& key, const std::vector<uint8_t>& plaintext,
                             const std::vector<uint8_t>& aad, std::string* error) {
    if (plaintext.size() > 16 * 1024 * 1024 || aad.size() > 1024 * 1024) {
        fail(error, "message or associated data exceeds size limit");
        return {};
    }
    std::array<uint8_t, kNonceSize> nonce{};
    if (!secureRandom(nonce.data(), nonce.size(), error)) return {};
    std::vector<uint8_t> out(kNonceSize + kMacSize + plaintext.size());
    std::copy(nonce.begin(), nonce.end(), out.begin());
    uint8_t* mac = out.data() + kNonceSize;
    uint8_t* cipher = mac + kMacSize;
    crypto_aead_lock(cipher, mac, key.data(), nonce.data(),
                     aad.empty() ? nullptr : aad.data(), aad.size(),
                     plaintext.empty() ? nullptr : plaintext.data(), plaintext.size());
    if (error) error->clear();
    return out;
}

bool decrypt(const Key32& key, const std::vector<uint8_t>& packet,
             const std::vector<uint8_t>& aad, std::vector<uint8_t>& plaintext,
             std::string* error) {
    plaintext.clear();
    if (packet.size() < kNonceSize + kMacSize ||
        packet.size() > 16 * 1024 * 1024 + kNonceSize + kMacSize ||
        aad.size() > 1024 * 1024) {
        fail(error, "invalid encrypted packet size");
        return false;
    }
    const uint8_t* nonce = packet.data();
    const uint8_t* mac = packet.data() + kNonceSize;
    const uint8_t* cipher = mac + kMacSize;
    const size_t cipherSize = packet.size() - kNonceSize - kMacSize;
    plaintext.resize(cipherSize);
    if (crypto_aead_unlock(plaintext.empty() ? nullptr : plaintext.data(), mac, key.data(), nonce,
                           aad.empty() ? nullptr : aad.data(), aad.size(),
                           cipherSize == 0 ? nullptr : cipher, cipherSize) != 0) {
        plaintext.clear();
        fail(error, "message authentication failed");
        return false;
    }
    if (error) error->clear();
    return true;
}
} // namespace vc::crypto
