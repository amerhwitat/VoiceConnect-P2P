# Secure channel envelope and replay protection

The shared core now includes `SecureChannel` (`src/core/secure_channel.*`). It wraps the existing XChaCha20-Poly1305 AEAD primitive in a versioned envelope with a monotonically increasing 64-bit sender sequence, authenticated header, caller-supplied session context, and a 64-message sliding replay window.

## Contract

- Construct only after the signed identity/ephemeral-key handshake succeeds and both peer identities are approved.
- Use a unique context string for the authenticated peer identities and session identifier. A context mismatch fails authentication.
- Use the direction-specific transmit and receive keys from the handshake.
- Deliver only the decrypted plaintext to application handlers.
- Destroy the channel when the peer is revoked, the session ends, or keys rotate.
- A failed authentication does not advance the replay window.
- Duplicate packets and packets more than 63 sequence positions behind the highest accepted packet are rejected.

## Verification added

`voiceconnect_secure_channel_test` checks directional key agreement, encrypted round-trip, exact replay rejection, stale packet rejection, tamper rejection, and session-context binding.

## Explicit limitations

This component is a tested transport primitive, **not an end-to-end integration claim**. The current Engine still constructs and handles legacy VCHM plaintext chat and voice packets. The new channel is not yet negotiated over the live signaling protocol or called by those packet paths. No key persistence, Double Ratchet, group sender-key protocol, multi-device key management, or independent security audit is supplied by this change. Production acceptance requires integrating the authenticated handshake and SecureChannel into Engine chat/voice/group traffic, platform keystore/keychain persistence, lifecycle/revocation handling, and two-device interoperability tests.


## Engine transport downgrade guard

The Engine now defaults `allow_legacy_plaintext` to `false`. In that mode it does not send legacy VCHM chat or voice packets and drops inbound legacy plaintext chat and voice before application parsing/decoding. A user may explicitly set `allow_legacy_plaintext=true` only for controlled compatibility testing with older clients; this is a downgrade, not secure transport. Missing or older settings files default to the secure-required behavior. This guard intentionally makes chat/voice unavailable until a verified per-peer SecureChannel lifecycle is integrated. It does not claim that encrypted Engine traffic is implemented.
