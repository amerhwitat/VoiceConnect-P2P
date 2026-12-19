// Authenticated ephemeral X25519 handshake and XChaCha20-Poly1305 message
// protection. Identity seeds and session keys must be held in platform secure
// storage by callers; this module deliberately does not persist private keys.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vc::crypto {
using Key32 = std::array<uint8_t, 32>;
using Nonce16 = std::array<uint8_t, 16>;

struct IdentityKeyPair {
    Key32 public_key{};
    std::array<uint8_t, 64> secret_key{};
    bool ready = false;
    IdentityKeyPair() = default;
    IdentityKeyPair(const IdentityKeyPair&) = delete;
    IdentityKeyPair& operator=(const IdentityKeyPair&) = delete;
    ~IdentityKeyPair();
    void wipe();
};

struct EphemeralKeyPair {
    Key32 public_key{};
    Key32 secret_key{};
    ~EphemeralKeyPair();
    void wipe();
};

struct HandshakeMessage {
    Key32 identity_public_key{};
    Key32 recipient_public_key{};
    Key32 ephemeral_public_key{};
    Nonce16 nonce{};
    std::array<uint8_t, 64> signature{};
};

struct SessionKeys {
    Key32 tx{};
    Key32 rx{};
    bool ready = false;
    SessionKeys() = default;
    SessionKeys(const SessionKeys&) = delete;
    SessionKeys& operator=(const SessionKeys&) = delete;
    ~SessionKeys();
    void wipe();
};

bool secureRandom(uint8_t* output, size_t size, std::string* error = nullptr);
bool generateIdentity(IdentityKeyPair& identity, std::string* error = nullptr);
bool createHandshake(const IdentityKeyPair& identity, const Key32& recipient,
                     EphemeralKeyPair& ephemeral, HandshakeMessage& message,
                     std::string* error = nullptr);
std::vector<uint8_t> encodeHandshake(const HandshakeMessage& message);
bool decodeHandshake(const uint8_t* data, size_t size, HandshakeMessage& message,
                    std::string* error = nullptr);
bool deriveSessionKeys(const Key32& local_identity_public,
                       const EphemeralKeyPair& local_ephemeral,
                       const HandshakeMessage& local_message,
                       const HandshakeMessage& remote_message,
                       bool local_is_initiator, SessionKeys& keys,
                       std::string* error = nullptr);
std::vector<uint8_t> encrypt(const Key32& key, const std::vector<uint8_t>& plaintext,
                             const std::vector<uint8_t>& associated_data = {},
                             std::string* error = nullptr);
bool decrypt(const Key32& key, const std::vector<uint8_t>& packet,
             const std::vector<uint8_t>& associated_data,
             std::vector<uint8_t>& plaintext, std::string* error = nullptr);
} // namespace vc::crypto
