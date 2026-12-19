# Unified native VoiceConnect acceptance gates

This checklist governs the consolidation branch and future releases. It deliberately distinguishes automated CI from real-world network and device acceptance.

## 1. Build and static quality

- [ ] Linux x86_64: CMake configure, full desktop/core build, CTest, package install/launch/uninstall.
- [ ] Windows x64: MSVC configure/build, CTest, MSI and ZIP install/launch/uninstall.
- [ ] macOS arm64 and x86_64 where runners are available: build, CTest, .app/DMG install and launch.
- [ ] OpenGL renderer builds and automated UI interactions pass on all three desktop OSes.
- [ ] Direct3D 11 renderer builds and UI interactions pass on Windows before support is claimed.
- [ ] AddressSanitizer/UndefinedBehaviorSanitizer on supported Linux CI; static analysis and dependency/SBOM scans.
- [ ] No stale/dead UI callbacks; each interactive control has a test or an explicit disabled state.
- [ ] All third-party dependencies have pinned versions, license notices and reproducible acquisition.

## 2. Core networking

- [ ] Protocol framing: truncated, oversized, malformed, unknown-version and replay tests.
- [ ] Configured peers resolve immediately at startup and refresh on bounded intervals.
- [ ] IPv4-only, IPv6-only and dual-stack modes tested.
- [ ] LAN discovery and contact exchange pass between separate processes.
- [ ] STUN transaction IDs, response source, message length, attribute length and mapped-address family are validated.
- [ ] ICE host/server-reflexive/relay candidate gathering is bounded and preserves partial results.
- [ ] ICE connectivity checks, nomination, consent freshness and ICE restart are implemented and tested.
- [ ] TURN Allocate/CreatePermission/ChannelBind, credential expiry and relay-only mode pass.
- [ ] Signaling authentication, authorization, heartbeat, backpressure, reconnect and rate limits pass.
- [ ] Federation is restricted to explicitly trusted hubs; profile discovery is opt-in and revocable.

## 3. Media and interaction

- [ ] Two-way audio on WASAPI, CoreAudio and ALSA/PulseAudio/PipeWire adapters.
- [ ] Device selection, mute, push-to-talk, gain, noise gate and hotplug work.
- [ ] Jitter/loss/congestion tests and sustained-call soak test.
- [ ] Video camera capture/encode/decode and permission revocation.
- [ ] Screen/window capture, explicit consent and stop-sharing revocation.
- [ ] Text/chat delivery, offline queue and history persistence.
- [ ] Arabic/English shaping, mixed-direction text, keyboard navigation and screen-reader labels.
- [ ] No visible UI control is inert; automated click/keyboard smoke tests cover all panes.

## 4. Privacy and data

- [ ] No automatic call, microphone, camera or screen capture.
- [ ] Opt-in local profile, peer memory and directory publication defaults are off.
- [ ] Peer memory and settings encrypted at rest using platform keystore integration.
- [ ] Export/delete and consent revocation tested, including restart.
- [ ] No credentials, private keys or production service secrets in source, logs or artifacts.
- [ ] Threat model, dependency audit and independent security review completed.

## 5. External acceptance matrix

Run and record each case with two physical devices on independently routed networks:

| Case | Network condition | Required result |
|---|---|---|
| A | same LAN | discovery, call, chat, contact exchange |
| B | separate public networks, ordinary NAT | direct ICE connection and stable audio |
| C | symmetric NAT / carrier NAT | relay fallback where available |
| D | restrictive outbound firewall, TURN-only | successful relay-only call |
| E | IPv4-only | all supported functions |
| F | IPv6-only | all supported functions |
| G | dual-stack | deterministic address selection and successful call |
| H | proxy configured | explicit proxy path succeeds; no silent direct fallback |
| I | signaling interruption | bounded reconnect and safe call recovery |
| J | device sleep/network change | ICE restart or clear recoverable error |
| K | 60-minute call | no crash, leak, unbounded queue or audio starvation |
| L | revoke mic/camera/screen consent | media stops immediately |

For each run, record app build ID, OS, architecture, network topology, ICE candidate pair, transport type, packet loss/jitter, duration, logs with secrets redacted, and pass/fail. A CI test or localhost test cannot satisfy this matrix.

## 6. Packaging and release

- [ ] Linux DEB/TGZ and optional RPM are installable and launch.
- [ ] Windows MSI and portable ZIP are installable and launch; upgrade/uninstall tested.
- [ ] macOS .app and DMG are installable and launch; signing/notarization status stated honestly.
- [ ] Each artifact has SHA-256 and SBOM; release manifest records source commit and CI run.
- [ ] No release is published with failing required checks or unaccepted security/network gates.
- [ ] Existing release tags remain immutable; consolidated product uses a new version/tag.

## Current baseline exclusions

The current mainline README explicitly says TURN allocation and ICE connectivity checks/nomination are not implemented; video and screen sharing are not implemented in the native app. Therefore these gates remain open until native code and evidence are added. The browser/Electron PR #8 reports related behaviours, but does not satisfy native C++ acceptance.
