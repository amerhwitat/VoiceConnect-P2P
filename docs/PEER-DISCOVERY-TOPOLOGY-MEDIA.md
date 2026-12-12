# Peer discovery, topology, Unicode and media roadmap

## Implemented in this change

- A deterministic in-memory peer/room topology model with peer-to-room edges.
- Strict UTF-8 validation (including supplementary-plane emoji, Arabic and other RTL scripts).
- New identities enter `PendingApproval`; observations cannot silently approve them.
- Explicit approve/revoke transitions; revoked identities cannot be resurrected by another observation.
- Endpoint policy accepts explicit UDP endpoints and HTTPS directory URLs. Plain HTTP is limited to local development/LAN endpoints.
- Expiry removes stale unapproved observations while preserving approved identities and revocation tombstones.

This is a core data/policy module, not a claim that new network transports, production authentication, or media codecs have been deployed.

## Discovery transport contract

1. **Local discovery:** use mDNS/DNS-SD and bounded UDP multicast/broadcast on interfaces the user has enabled. Do not sweep arbitrary public IPv4/IPv6 ranges or probe unrelated hosts/ports.
2. **Known addresses:** resolve only user-entered, imported, or previously authenticated peer endpoints. Validate DNS results and apply rate limits.
3. **Internet discovery:** use an explicitly configured HTTPS room-directory/rendezvous service. Authenticate requests, use short-lived signed responses, bind peer IDs to public keys, enforce expiry/replay protection, and provide revoke/leave operations.
4. **HTTP:** permit only loopback/LAN development endpoints. Never send identity tokens, contact lists, TURN secrets, or private room metadata over public cleartext HTTP.
5. **Approval:** discovery is not consent. First contact is pending; the user explicitly approves the cryptographic identity before messaging, audio, video, recording, or file exchange.

## Topology and optional model assistance

The topology model is the source of truth for peer and room relationships. A future RNN/LLM/deep-learning component may summarize clusters, suggest duplicate room labels, and rank likely routes using opt-in metadata. It must not invent peers, infer identities from IP addresses, approve contacts, or initiate connections. Keep graph inference local or send only minimized, consented metadata to an explicitly configured model service. Display model confidence and the evidence used.

## Chat and Unicode

Use UTF-8 end-to-end, preserve original message bytes, validate at ingress, and render with a shaping-capable text stack (HarfBuzz/FriBidi or platform equivalents). Emoji and icons are Unicode text or licensed bundled assets; never rely on a font having a glyph without a fallback chain. Sanitize control characters and enforce message/metadata size limits.

## Audio/video/recording

The current native transport is voice/chat oriented. A complete media feature requires:
- WebRTC-compatible ICE agent with authenticated STUN/TURN credentials, connectivity checks, nomination, consent freshness, and relay-only test mode.
- DTLS-SRTP (or equivalent audited end-to-end media protection) for audio/video; never send raw media on discovery sockets.
- Camera/microphone/screen-capture permission UX per platform; explicit recording consent and visible recording state.
- Negotiated codecs, adaptive bitrate, jitter buffering, packet-loss concealment, A/V sync, bandwidth limits and reconnect handling.
- Keychain/Keystore-backed secrets and secure local history controls.

## Platform release gates

- **Android:** signed APK/AAB, camera/microphone permission tests, real two-device LAN and external-network tests.
- **iOS:** native SwiftUI/UIKit application and Objective-C++ bridge, AVAudioSession/AVCaptureSession, signed archive/IPA and provisioning; test two physical devices.
- **Desktop/native:** integrate the graph into the UI and persist it transactionally; exercise Windows/Linux/macOS.
- **TURN/ICE:** protocol-level Allocate, CreatePermission, ChannelBind, Refresh, nomination, selected-pair state and actual relayed media packets; include TURN-only and failure tests.
- **Privacy/security:** authenticated identity, explicit approval, revocation, abuse controls, audit logs, consent, data minimization and deletion/export controls.

## Validation added

Core tests cover valid Arabic/emoji UTF-8, malformed UTF-8, HTTPS versus cleartext HTTP policy, UDP endpoint policy, room graph edges, pending approval, explicit approval, revocation, and anti-resurrection behavior.

No public internet scan, production relay, signed mobile release, or physical-device acceptance is claimed by these unit tests.
