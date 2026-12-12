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
