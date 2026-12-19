# Open-source communication feature parity and implementation contract

This document defines a feature-complete direction for VoiceConnect P2P using common capabilities found across open-source communication projects (for example Signal, Matrix/Element, Jami, Briar and Mumble). It is a capability checklist, not a claim that those projects' protocols, code, branding or security properties are reused.

## Product surface

- One-to-one and group text conversations; message history, edits/deletes, replies, reactions, delivery/read state, typing/presence and search.
- Direct and room-based voice/video; mute, deafen, camera toggle, device selection, screen share, call controls, participant roster, reconnect and network-quality indicators.
- Contacts, invitations, QR/contact exchange, block/report, trust requests, device/session management and revocation.
- Rooms/spaces/channels, roles, moderators, invite links, membership approval, topic/pinned messages and room discovery.
- Attachments, images, audio clips, documents, previews, transfer progress, size limits, resumable transfers and malware-safe handling.
- LAN discovery, authenticated Internet rendezvous, peer cache, STUN/ICE, TURN relay fallback and IPv4-first/IPv6-opt-in policy.
- End-to-end encryption, forward secrecy, key verification, safety numbers/fingerprints, encrypted local storage, secure backup/export and metadata minimization.
- Push notifications, background delivery, native call integration, audio route changes, Bluetooth/headset support and interruption recovery.
- Accessibility, screen-reader labels, dynamic type, keyboard navigation, reduced motion, high contrast, RTL/BiDi, Arabic shaping and localization.
- Privacy dashboard, permissions, export/delete account data, retention controls, diagnostics with redaction and transparent connection state.
- Moderation and abuse controls: rate limits, spam reporting, room permissions, invite throttling and safe link/file handling.

## Platform parity matrix

| Capability | Shared C++ core | Android | iOS | Desktop / OS shells |
|---|---|---|---|---|
| Contacts, LAN discovery, room/peer directory cache | Partial implementation | UI + JNI bridge | UI + Objective-C++ bridge | Aurora shell transport/UI |
| One-to-one chat | Core send path exists; history/status parity pending | Basic UI | Basic UI | Shell UI |
| Group chat / rooms | Not complete | Not complete | Not complete | Not complete |
| Voice calls | Native engine path exists; production ICE/TURN acceptance pending | Basic call controls | Basic call controls | WebRTC shell transport; operator config required |
| Video / screen share | Not complete | Not complete | Not complete | Video disabled by default |
| Identity / E2EE / device verification | Not production accepted | Pending | Pending | Pending |
| TURN allocation, permissions, channel bind, relay traffic | Not complete | Shared core pending | Shared core pending | Configuration only |
| Push / background calling | Not complete | Pending Telecom + FCM integration | Pending PushKit + CallKit | OS notification bridge pending |
| Files / media attachments | Not complete | Pending | Pending | Pending |
| Accessibility / localization | Partial Unicode path; full BiDi/RTL not accepted | Pending | Pending | Partial |
| Moderation / privacy controls | Partial trust-pending state | Pending | Pending | Partial |

## Implementation order and release gates

1. **Foundation:** shared versioned API, stable peer/room/message models, SQLite schema migrations, authenticated HTTPS directory client, explicit approval and cryptographic identity.
2. **Secure messaging:** audited E2EE protocol integration, device keys, key-change warnings, message encryption, attachment encryption, history sync and backup recovery. Do not invent cryptography.
3. **Connectivity:** complete STUN parsing, ICE connectivity checks and nomination, selected-pair state, TURN Allocate/CreatePermission/ChannelBind/Refresh, relay packet path, relay-only tests and IPv4/IPv6 matrix.
4. **Calling:** native audio/video lifecycle, device routing, echo/noise processing, reconnect, Android Telecom/foreground service and iOS CallKit/PushKit. Physical two-device and interruption tests required.
5. **Rooms and media:** group membership, roles, moderation, file transfer, screen sharing, recording only with explicit consent and visible indicators.
6. **Parity and polish:** notifications, search, accessibility, Arabic/RTL shaping, localization, avatar packs, themes, diagnostics and export/delete controls.
7. **Release:** reproducible builds, SBOM/license audit, dependency scanning, signed Android release, Apple-signed/provisioned IPA, desktop packages and install/upgrade/rollback tests on each OS.

## Safety and product rules

- Discovery is not authentication. Internet-discovered peers remain pending until identity verification and explicit approval.
- Never auto-connect, auto-answer, silently record, silently enable camera, or silently trust a new device.
- Do not ship shared credentials, TURN secrets, private signing keys or test bearer tokens.
- Show actual call state from the media transport; a signaling socket alone is not a connected call.
- Do not mark a capability complete from a UI mock, catalogue entry, compile-only job or unsigned package.
- Preserve upstream licenses and attribution. Do not copy third-party app logos, proprietary assets or UI artwork; VoiceConnect artwork must be original.

## Acceptance evidence

Every feature must have: implementation commit, unit/integration tests, platform build, runtime test, security/privacy review where applicable, and device/OS matrix evidence. Track each result as `implemented`, `build-verified`, `runtime-verified`, or `production-accepted`; never collapse these states.


## 2026-12-13 implementation update

### Implemented in the current mobile rebuild branch
- Peer discovery cache now has explicit Pending / Approved / Blocked trust transitions.
- Approval is bound to the peer's observed 64-character hexadecimal public-key fingerprint; a fingerprint change resets approval to Pending.
- Revocation tombstones are serialized with the discovery cache and survive rediscovery. A revoked peer cannot be auto-approved.
- Added a shared C++ group-room policy model with owner/moderator/member roles, join requests, invitations, approvals, moderator promotion/demotion, mute/unmute, kick, ban and unban, bounded membership, and JSON round-trip.
- Added unit tests for trust lifecycle, fingerprint changes, durable revocation and group moderation transitions.

### Important security qualification
The fingerprint comparison is a trust-policy gate, not cryptographic proof that a peer controls the corresponding private key. A reviewed Ed25519/X25519 + authenticated key exchange implementation and secure key storage are still required before calling peer identity verified or messages end-to-end encrypted. Do not send sensitive content based only on the current fingerprint field.

### Still not implemented or production-accepted
- Room policy is a core model; it is not yet enforced by a live group-message transport or rendezvous authorization middleware.
- No production end-to-end encryption, ratchet, key rotation, multi-device identity, attachment encryption or cryptographic device revocation.
- ICE currently gathers host/server-reflexive candidates and parses STUN Binding responses. It does not perform complete ICE connectivity checks, nomination, consent freshness, or TURN Allocate/CreatePermission/ChannelBind/Refresh and relayed media/data transfer.
- No production video/screen-share pipeline, push delivery, background call lifecycle, mobile OS call integration, or physical two-device acceptance.
- Arabic RTL/BiDi shaping and full accessibility parity remain unverified.

These additions are foundations with unit-test coverage; they do not upgrade the overall release status to production-ready.


## 2026-12-13 implementation increment

### Shared core additions
- Vendored Monocypher 4.0.2 and added a signed Ed25519 identity handshake binding both peer identities and fresh ephemeral X25519 keys.
- Added transcript-bound SHA-512 HKDF directional session keys and XChaCha20-Poly1305 authenticated message encryption/decryption.
- Added handshake framing, signature, recipient-binding, directional-key and tamper-rejection tests.
- Added ICE candidate-pair checklist state: pair priorities, frozen/waiting/in-progress/succeeded/failed transitions, controlling-side nomination, controlled-side peer nomination, timeout handling and consent expiry.
- Added a coturn deployment template and authenticated rendezvous endpoint for short-lived coturn REST credentials.
- Shared source and tests are being propagated into ChimeraIIOS, OctavianOS and LinuxKoronos.

### Not yet connected to production transports
- The crypto API is not yet called by Engine's existing VCHM chat/voice packet paths; current traffic must not be described as end-to-end encrypted.
- The ICE checklist is a scheduler/state model. It is not yet driven by authenticated STUN Binding checks over peer candidate sockets, trickle-ICE signaling, or a selected media/data transport.
- Coturn configuration and REST credential issuance are deployment foundations, not proof of a live TURN service or native TURN Allocate/CreatePermission/ChannelBind/Refresh/relay traffic.
- Group moderation remains a core policy model and is not yet enforced in live room message delivery.
- Android Keystore/iOS Keychain/OS vault persistence, ratchets, replay protection, group encryption, push/background calling, video/screen share and physical-device acceptance remain outstanding.

Do not mark the feature-parity checklist complete until the actual transport paths, secure storage, deployed relay and external two-peer tests pass.


## 2026-12-14 media implementation update

### Electron/browser client
- Restored the previous Electron/WebRTC application as a separately buildable client under `clients/electron-webrtc/`; it is not the native C++ transport.
- Camera and microphone capture include independent consent prompts, device selection, mute/camera toggles, requested capture resolution/FPS, and browser/OS echo-cancellation, noise-suppression and automatic-gain preferences.
- Screen sharing uses the browser/OS source picker. If the capture provider supplies system audio, the client adds it as a separate audio track; unsupported or unselected system audio is not fabricated.
- Local video preview effects are separate from the outgoing camera pipeline. An explicit opt-in canvas path can process camera frames before transmission; screen-share video remains a distinct source.
- Optional Web Audio presets are provided for voice clarity, warm voice, telephone-band and broadcast compression. These are DSP presets, not certified noise-removal or studio-quality effects.
- Remote media tracks are aggregated so camera, screen and system-audio tracks do not overwrite one another in the peer preview.

### Window management
- Native GLFW desktop shell has explicit minimize, maximize and restore controls in its custom title bar.
- Electron desktop windows use platform-native window decorations and OS window controls.
- Android and iOS use their platform-managed lifecycle, app switcher and supported split-screen/windowing behavior; desktop maximize/minimize semantics are not portable mobile controls.

### Open-source integration and licensing
- `libdatachannel` is pinned as an optional MPL-2.0 native WebRTC/DTLS-SRTP build foundation. It is not yet connected to the native C++ call lifecycle.
- FFmpeg/libavfilter is a researched future option for native media processing; it is not currently linked or vendored. Any future build must explicitly select a license-compatible LGPL-only configuration or document GPL obligations for enabled components.
- OBS Studio is used only as a feature/reference project for capture and filter architecture; no OBS source or GPL-2.0 code is copied into VoiceConnect.
- Preserve upstream notices and audit dependency licenses before distributing artifacts. The Electron legacy subtree has no separate project license, so redistribution rights must be resolved before publication.

### Validation boundary
The Electron/WebRTC workflow validates source syntax, tests, packaging, and screenshot capture. Native libdatachannel CI validates dependency/core compilation. Neither is a substitute for remote two-device calls, TURN-only relay tests, physical mobile tests, media-quality measurements, or signing/notarization.


### Electron display capture platform details

- The Electron main process now registers `session.defaultSession.setDisplayMediaRequestHandler` and uses `desktopCapturer.getSources` with an explicit native source-selection dialog. The handler is consent-gated and fails closed when the trusted local renderer has not requested screen sharing.
- Electron's `useSystemPicker` option is enabled where the OS provides it (currently macOS 15+); other platforms use the application source picker/OS capture portal.
- Electron's explicit `audio: 'loopback'` route is enabled only on Windows. The macOS 15+ native system picker may expose audio through the OS picker; the app reports system audio only when the returned track is live. Linux screen capture remains video-only in this implementation; PipeWire returns the user-selected source through its portal.
- macOS package metadata includes `NSAudioCaptureUsageDescription`. Users still need to grant the relevant OS privacy permission. A returned audio track may be ended when the OS permission is missing, so the UI checks track state and does not claim system audio is active.
