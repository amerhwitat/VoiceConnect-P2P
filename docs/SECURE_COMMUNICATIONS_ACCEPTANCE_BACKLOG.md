# Secure communications implementation and OS acceptance backlog

Status: OPEN. This document defines implementation and release evidence; it does not claim these features are complete.

## Security invariants
- Secure-required peers and rooms fail closed. No silent fallback to VCHM plaintext.
- Discovery GUIDs, nicknames, IP addresses, and directory records are not cryptographic identity.
- Private identity keys and TURN credentials never appear in JSON settings, logs, initramfs, ISO assets, or client packages.
- A primitive/unit test is not proof of live Engine integration or production acceptance.

## SEC-01 — Platform identity vault
Provide a versioned identity-vault interface. Android uses a non-exportable Android Keystore wrapping key and authenticated encrypted identity material; iOS uses Keychain with explicit accessibility/access-control and migration behavior; Windows uses DPAPI/CNG; macOS uses Keychain; Linux uses Secret Service/libsecret. If a secure backend is unavailable, secure identity creation must fail rather than write plaintext. Test restart persistence, corruption, invalidation, backup/restore, reset, and secret leakage.

## SEC-02 — Peer identity and approval
Key peer trust by the full Ed25519 public key/fingerprint. Verify signatures before state mutation. Bind first-use approval to the exact fingerprint and explicit user confirmation; support revoke, block, key-change warnings, and per-device identities. Never trust GUID or rendezvous metadata as identity proof.

## SEC-03 — Authenticated handshake lifecycle
Define a bounded, versioned signaling schema containing both identity keys, recipient binding, ephemeral X25519 keys, fresh nonces, session ID, role, transcript hash, protocol version, and expiry. Sign and authenticate the complete transcript. Reject wrong-recipient, expired, duplicate nonce/session, malformed, unknown-version, identity-mismatch, and downgrade messages. Use explicit states (pending approval, negotiating, established, closing, expired, revoked), bounded timeouts, replay cache, and secret wiping on every terminal path.

## SEC-04 — Live per-peer SecureChannel
Own channels in a concurrency-safe per-peer session registry. Derive independent directional keys bound to the authenticated transcript and both full identities/session ID. Encrypt chat and voice before network transmission; authenticate and replay-check before parsing or audio decoding. Reject plaintext at ingress for secure-required sessions. Wipe keys on rekey, revoke, call end, timeout, and shutdown.

## SEC-05 — Ratchet and group encryption
Specify and independently review Double Ratchet state, DH ratchet, skipped-key bounds, out-of-order delivery, persistence and recovery. Specify group sender-key distribution, sender authentication, epochs, membership-change rotation, replay protection, and removal. Do not claim E2EE group support before adversarial membership-churn tests pass.

## SEC-06 — Moderation
Enforce membership, ban/mute, role, and message policy at authoritative signaling and delivery boundaries. Client UI policy alone is insufficient. Test stale membership, spoofed sender, replay, revoked users, and policy-version changes.

## SEC-07 — ICE/TURN
Complete connectivity checks, nomination, selected-pair state, consent freshness, restart, and teardown in the real call path. Test a deployed coturn service for Allocate, CreatePermission, ChannelBind, Refresh, relay traffic, expiry, and forced relay-only behavior. Obtain short-lived scoped TURN credentials from an authenticated service; never embed static secrets.

## SEC-08 — External and release acceptance
Run two independently provisioned physical devices on distinct external networks: direct and forced relay-only. Verify authenticated identity, encrypted chat and voice, replay/downgrade rejection, rekey, revocation, and moderation. Run Android/iOS/Windows/macOS/Linux lifecycle tests; iOS production release requires a signed device build. Publish commit SHA, workflow IDs, artifact digests, test logs, and security review. Unit tests alone are insufficient.

## OS-specific acceptance
- ChimeraIIOS: connect vault/session lifecycle to the real Chimera credential and user-session services; test Live/Installer/Recovery and actual booted image. Shared-core CI is not native OS acceptance.
- OctavianOS: connect vault/session lifecycle to the real Octavian user/session manager; test isolation, logout, suspend/resume, update, and native boot-to-desktop path.
- LinuxKoronos: integrate a protected native credential vault; keep keys out of kernel/bootloader/initramfs/ISO; prove a freestanding native Koronos boot and native network/audio lifecycle. Hosted-runtime ISO is not freestanding-kernel acceptance.
- VoiceConnect-P2P: integrate the live Engine signaling, chat, voice, room, and ICE/TURN paths. Existing crypto primitives and SecureChannel envelope are not this integration.

## Current known boundary
The repository family currently has Ed25519/X25519 and AEAD primitives plus a SecureChannel envelope/replay-window primitive. VoiceConnect Engine has a default-off legacy plaintext compatibility guard. These do not provide platform key persistence, verified peer approval, a live authenticated handshake, per-peer session registry, encrypted Engine chat/voice, ratchet/group encryption, production moderation, deployed TURN proof, external-device acceptance, or freestanding native Koronos acceptance. Keep these gates open until independently evidenced.
