# VoiceConnect P2P — Communication Feature Catalogue

This catalogue is a product scope and implementation/verification checklist, not a claim that every feature is already shipped. Preserve the native C++ core and the existing VCHM protocol; add capabilities behind versioned protocol negotiation and feature flags. Do not copy proprietary implementations, branding, emoji artwork, or protocol code. Reuse only compatible open-source components under their actual licenses and retain notices.

## Existing baseline (verified in the current project documentation)
- Native C++17/OpenGL/ImGui desktop client; IPv4-first ICE/STUN gathering and diagnostics; dual-stack UDP transport.
- Peer identities, presence/discovery, contacts, rooms/lobbies, text chat, audio capture/playback and jitter buffering.
- English/Arabic UI and RTL shaping.
- Portable JSON backup/restore in the core (not yet exposed in all client UIs).
- Windows, Linux, macOS packaging workflows; Android native bridge and iOS UIKit target exist.

## Full communication product scope

### Messaging and conversations
- 1:1 and group conversations; private/public rooms; threaded replies; message reactions; edit/delete; reply/forward/quote; pin/bookmark; drafts; scheduled send; read/delivery receipts; typing and recording indicators.
- Text formatting, code blocks, link previews with safe fetch controls, mentions, hashtags, polls, announcements, pinned notices and searchable history.
- Disappearing messages with per-chat timers; local retention policies; message export; multi-device history sync.
- Offline queue/store-and-forward with expiry, deduplication, acknowledgements and retry backoff.
- Attachments: photos, video, audio, documents, location cards, contact cards and arbitrary files; chunking, resume, size limits, SHA-256 integrity checks and malware-scan integration hooks.

### Calls and live collaboration
- 1:1 and group voice/video calls; call waiting, hold, mute, speaker, Bluetooth/headset routing, device selection and echo/noise controls.
- Screen/window sharing, camera switching, picture-in-picture, call links, lobby/waiting room, host/moderator roles, hand raise and participant management.
- Network adaptation, congestion control, packet-loss concealment, jitter adaptation, TURN relay fallback and ICE connectivity checks/nomination.
- Push notifications and incoming-call wake-up paths appropriate to Android/iOS platform policy.

### Identity, profiles and social UX
- Multiple local profiles/accounts; profile name, status, bio, avatar, presence privacy, block/mute/report and contact verification.
- QR/invite links, address-book matching only with explicit consent, contact import/export, trusted-device list and session revocation.
- Original avatar library, user-selected photos, generated initials/colour fallback, crop/rotate and per-profile visibility controls.
- Emoji picker, skin-tone support, reactions, stickers/GIF support and accessible text labels; ship a clearly licensed emoji set or native system emoji, never copied proprietary artwork.

### Privacy, security and resilience
- End-to-end encryption design review before release; authenticated key exchange, forward secrecy, post-compromise recovery, safety-number/QR verification, device linking and key transparency plan.
- Encrypted local database, secure key storage using Android Keystore/iOS Keychain/desktop OS vault, encrypted backups, optional passphrase and recovery-key flow.
- Metadata minimization, privacy-preserving discovery, proxy/Tor configuration hooks, abuse controls, rate limits, spam reporting and safe attachment handling.
- Explicit threat model, protocol specification, dependency/SBOM inventory, reproducible builds, security audit and vulnerability disclosure policy.
- Do not label the current VCHM transport end-to-end encrypted until cryptographic implementation and independent tests prove it.

### Federation and interoperability (optional, separate milestones)
- Documented public protocol and stable version negotiation; gateway/bridge interfaces for Matrix, XMPP/OMEMO and SIP/WebRTC where licensing and protocol semantics permit.
- Self-hostable discovery/relay services; federation trust controls; no silent message forwarding to third-party networks.
- Import/export adapters with clear warnings where encryption, reactions, receipts or attachments cannot be preserved.

### Accessibility, localization and customization
- Arabic/English and extensible translation catalogues; RTL mirroring; screen-reader labels; keyboard navigation; scalable text; high contrast; reduced motion.
- Light/dark/system themes, accent palette, compact/dense layouts, notification controls and per-chat appearance.
- Original sound themes and optional haptics; no forced autoplay.

## Mobile parity and release gates

### Android APK
- Native app lifecycle, permissions rationale, foreground call service, notification channels, runtime microphone/camera/media permissions, audio focus and Bluetooth routing.
- Adaptive launcher icon (foreground/background/monochrome), splash screen, adaptive layouts, deep links, share intents, scoped-storage file picker, secure backup/restore.
- Test arm64-v8a and any other explicitly supported ABI; debug APK is not a production release. Sign release builds with user-controlled secrets, never commit signing keys.

### iOS IPA
- UIKit lifecycle, permission strings, CallKit/PushKit integration only when configured and compliant with Apple policy, AVAudioSession routing, background modes and universal links.
- AppIcon asset catalogue, launch screen, share extension/file import where supported, Keychain storage and Files-based backup/restore.
- CI can create unsigned simulator/device candidates; distribution IPA requires valid signing identity, provisioning profile, entitlements and archive validation. Never claim unsigned IPA is installable distribution output.

### Cross-platform acceptance
- Every visible control has a real action, disabled/loading/error/success states and keyboard/accessibility semantics.
- Shared core tests plus Android emulator/device, iOS simulator/device, Windows, macOS and Linux smoke tests.
- Network matrix: LAN, IPv4 internet, IPv6-only fallback, symmetric NAT, relay-only, packet loss, roaming, offline/reconnect and low bandwidth.
- Privacy/security tests: malformed packets, replay, downgrade, key rotation, backup tampering, local data permissions and notification leakage.
- Publish signed release packages, SHA-256 checksums, SBOM, source revision, build provenance and known-limitations notes.

## Artwork and asset inventory
- `assets/brand/voiceconnect-mark.svg`: original scalable brand mark for app icon derivation and documentation.
- `assets/avatars/voiceconnect-avatar-collection.svg`: original six-profile avatar artwork sheet. Export individual square avatars for profile selection; do not use the sheet as a single avatar.
- Emoji: prefer OS-native emoji rendering or a separately licensed open emoji pack; keep emoji as Unicode text in messages, not embedded raster images.
- Mobile icon export matrix still required: Android adaptive foreground/background/monochrome densities and iOS AppIcon sizes. The SVG masters are source artwork, not a complete platform icon bundle.

## Status convention
- **Implemented** means source code exists and tests exercise it.
- **Partial** means some plumbing exists but the complete user-visible workflow is missing.
- **Planned** means no implementation has been verified.
- A build artifact is not proof of feature completeness or production signing.
