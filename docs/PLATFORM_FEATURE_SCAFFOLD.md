# VoiceConnect P2P — Cross-Platform Feature Scaffold

Status: implementation contract and integration scaffold. This document distinguishes
working capabilities from adapter seams and planned work; it does not mark a feature
complete merely because a UI control or interface exists.

## Supported targets and adapter boundaries

| Target | Existing application layer | Platform work required for feature parity |
|---|---|---|
| Windows x64 | C++17 desktop, ImGui, OpenGL/DirectX packaging | WASAPI audio device adapter, Windows notifications, MSI/ZIP signing |
| Linux x64 | C++17 desktop, ImGui/OpenGL, DEB/TAR/RPM | PipeWire/PulseAudio device adapter, desktop notifications, distro packaging |
| macOS arm64/x64 | Desktop packaging scaffold and native mobile bridge reuse where appropriate | CoreAudio adapter, AppKit lifecycle, notarized DMG |
| Android | Kotlin Activity + JNI C++ bridge | Audio focus, foreground-call service, runtime permissions, Android notification and route handling |
| iOS | Objective-C++ bridge | AVAudioSession lifecycle, CallKit integration, microphone permissions, background audio entitlement |

Shared protocol, identity, crypto, discovery, room policy and call-state logic belong
in `src/core` or the reusable `core` library. Platform-specific APIs must stay behind
small adapters. UI code must not implement cryptography, signaling, ICE, or media
transport independently.

## Feature contracts

### 1. Voice session lifecycle
- Shared states: idle, preparing, gathering, ringing, connecting, connected,
  reconnecting, ending, ended, failed.
- Every transition has a timeout, cancellation path, and user-visible diagnostic.
- Audio capture/playback starts only after authorization and a secure session is
  established; stop and release devices on every terminal transition.
- Desktop, Android and iOS screens render the same state and failure reason.

### 2. Secure peer transport
- Use authenticated peer identity and authenticated signaling before accepting
  session descriptions or candidates.
- Integrate the existing ICE adapter into the actual call path; gather, trickle,
  validate, nominate and monitor candidate pairs.
- Support direct UDP first and configured TURN relay fallback. Never imply that a
  discovered public IP is itself a usable voice route.
- Establish an authenticated encrypted media channel with replay protection and
  key rotation before sending voice frames.
- Do not log ephemeral TURN credentials, private keys, SDP secrets or raw audio.

### 3. Contacts, rooms, presence and discovery
- Keep peer identity stable and independent of IP address or optional map metadata.
- Make room listing, join/leave, mute/block and presence semantics consistent
  across every client.
- Blocked peers are filtered consistently from map, search, invitations and calls.
- Discovery cache entries have expiry, schema versioning and explicit refresh errors.

### 4. Consent-aware peer globe
- Plot only coordinates explicitly shared by the peer.
- Validate finite WGS84 latitude/longitude and clear cached coordinates on opt-out.
- IP-only peers remain visible as unmapped; never infer or fabricate coordinates.
- Provide a non-map list view for accessibility and small-screen clients.

### 5. Video and screen sharing (scaffold only)
- Define capability negotiation, permission flow, codec selection, bandwidth
  adaptation, pause/resume and teardown before enabling UI controls.
- Video and screen capture remain disabled until a working encrypted media path,
  platform permission handling and resource limits pass tests on each target.
- Never present a placeholder button as a completed feature.

## Shared API seams

Implement platform adapters against narrow interfaces rather than duplicating business
logic:

- `IAudioDevice`: enumerate, request permission, open, read/write frames, route change,
  suspend/resume and close.
- `ICallPlatform`: foreground/background lifecycle, call notification, audio focus,
  incoming-call presentation and user action callbacks.
- `ISecureSignalingTransport`: authenticated message send/receive, bounded queues,
  reconnect and cancellation.
- `IPeerDiscovery`: register, refresh, expire and revoke peer records.
- `IUserConsent`: query and update microphone, location-sharing, camera and screen
  capture consent without persisting secrets.

The shared call controller owns state transitions. Adapters report events; they do not
silently change session state or bypass authorization.

## Cross-platform acceptance gates

A feature is complete only when all applicable targets pass the same contract tests:

1. Build the shared core and run unit tests with sanitizers where supported.
2. Build desktop targets on Windows and Linux; build/signing checks on macOS.
3. Build Android APK and run JVM/JNI plus device smoke tests.
4. Build iOS device and simulator targets and run bridge/unit smoke tests.
5. Exercise two-peer loopback and two-network ICE tests, including TURN fallback,
   packet loss, reconnect, cancellation and blocked-peer cases.
6. Verify microphone/camera/location consent, opt-out cache clearing and secret-free
   logs on each platform.
7. Publish per-platform artifacts only from the exact tested commit. Attach checksums
   and build evidence to the release.

## Delivery sequence

- **P0 — Transport correctness:** complete authenticated signaling, ICE call-path
  integration, TURN relay fallback and encrypted voice media.
- **P1 — Platform audio:** finish CoreAudio, WASAPI, PipeWire/PulseAudio and mobile
  audio-session adapters with lifecycle tests.
- **P2 — Product parity:** align contacts, rooms, presence, discovery, diagnostics and
  consent controls across desktop and mobile.
- **P3 — Reliability:** reconnect, network-change recovery, device switching,
  accessibility, localization and offline/error states.
- **P4 — Optional media:** video and screen sharing only after P0–P3 gates pass.

## Current known limitations

The current repository documentation identifies the libjuice adapter as a transport
foundation rather than the application's call transport; the legacy VCHM UDP audio
path remains. Video capture/encoding and screen sharing are not implemented. Mobile
bridges exist, but platform-specific call lifecycle/audio parity requires validation.
These gaps must remain visible in release notes until the acceptance gates above pass.
