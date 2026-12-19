# VoiceConnect cryptographic identity and session protection

## Implemented C++ API

The shared core now vendors Monocypher 4.0.2 (BSD-2-Clause OR CC0-1.0) and provides `src/core/crypto.{h,cpp}`.

- Ed25519 identity keypair generation from the operating system cryptographic random source.
- Signed handshake messages bind the sender identity key, intended recipient identity key, ephemeral X25519 public key and fresh 128-bit nonce.
- Handshake wire encoding is versioned and rejects malformed framing or invalid signatures.
- Ephemeral X25519 shared-secret derivation rejects an all-zero result.
- SHA-512 HKDF derives independent initiator-to-responder and responder-to-initiator keys from a role-ordered transcript.
- XChaCha20-Poly1305 encrypt/decrypt supports caller-supplied associated data, a fresh 192-bit nonce, authentication failure rejection and bounded payload sizes.
- Secret identity, ephemeral and session key buffers are wiped when their objects are destroyed.

## Tests

The core test suite checks:
- independent identity generation;
- signature verification and tamper rejection;
- recipient identity binding;
- matching directional session keys at both peers;
- encrypted Unicode message round-trip;
- associated-data-bound authentication and ciphertext tamper rejection.

## Integration and security limits

This is a cryptographic primitive and handshake/session-key API, not yet an end-to-end messaging release.

- The Engine's existing VCHM chat and voice packet paths do not yet invoke this API. Do not label existing chats/calls encrypted.
- The application does not yet persist identity private keys in Android Keystore, iOS Keychain, or an OS credential vault. Callers must not write private keys to ordinary settings/history JSON.
- No double-ratchet, per-message forward secrecy, skipped-message key handling, group sender-key protocol, multi-device identity, cryptographic device revocation, verified-key UX or replay-cache persistence is implemented.
- A new signed ephemeral handshake derives fresh session keys, but identity-key rotation and recovery are not implemented.
- The implementation has not undergone an independent protocol review or security audit. Production deployment requires one, plus platform secure-storage integration and authenticated signaling binding.

Treat this as a tested cryptographic foundation only. Do not use it as the sole basis for claiming Signal-grade security or production end-to-end encryption.
