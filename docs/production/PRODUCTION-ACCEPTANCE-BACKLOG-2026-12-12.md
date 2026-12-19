# VoiceConnect-P2P — Network and Release Production Acceptance
Date: 2026-12-12
Status: test contract; queued CI runs and source-level tests are not external-network acceptance.

## Discovery and identity
- Integrate the room-directory HTTPS client consistently across native C++, Electron, Android and iOS.
- Persist peers and rooms through a versioned, bounded, corruption-tolerant cache.
- Require explicit connection approval and authenticated peer identity; define key rotation, revocation, replay protection and trust UX.
- Never treat a directory response as authenticated identity by itself.

## ICE/TURN transport
- Complete STUN gathering, TURN allocation, ICE connectivity checks, nomination, consent freshness, relay fallback, refresh and teardown.
- Support TURN-only mode with credentials supplied through a secure runtime channel.
- Add deterministic tests for symmetric NAT, blocked UDP, TCP/TLS relay, credential expiry, server failure, interface changes and IPv4/IPv6 policy.
- Do not log secrets or persist ephemeral credentials.

## Media and platform parity
- Define protocol/version compatibility across native C++, Electron, Android and iOS.
- Validate camera/microphone permissions, device changes, mute, call teardown, background/foreground lifecycle and resource cleanup.
- Distinguish implemented Electron functionality from native/mobile parity.

## External two-device acceptance
- Use two physical devices on independent networks, not loopback or same-LAN-only.
- Run direct ICE, TURN-preferred and TURN-only scenarios.
- Verify authenticated peer discovery, explicit approval, bidirectional audio/video/data, packet-loss/reconnect behavior and clean teardown.
- Attach sanitized logs, network topology summary, server configuration fingerprint (no secrets), build commit and artifact hashes.

## Packaging
- Produce signed/notarized Windows, Linux and macOS packages from pinned commits.
- Produce Android APK/AAB and iOS IPA only for explicitly supported signing/deployment paths.
- Publish checksums, SBOM, provenance and installation/upgrade/rollback instructions.
- Exit: all claimed platform packages install and launch on supported targets, with smoke and upgrade evidence.

## Security
- Threat-model directory poisoning, impersonation, replay, credential theft, malicious peers, denial of service and metadata leakage.
- Apply rate limits, input validation, bounded parsing, secure storage and transport encryption.
