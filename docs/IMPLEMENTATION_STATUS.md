# VoiceConnect implementation status

This file distinguishes code present in this repository from end-to-end product acceptance. A passing compile or unit test is not evidence of interoperable Internet calling.

## Implemented in this source tree

| Area | Evidence | Scope / limitation |
| --- | --- | --- |
| Identity and account primitives | `tests/core_test.cpp`, `core/tests/identity_test.cpp` | Unit-test coverage; not a security audit |
| VCHM framing, LAN discovery, lobbies, chat and contacts | `src/core/protocol.cpp`, `src/core/engine.cpp`, core tests | Custom application protocol; LAN discovery is not Internet signaling |
| Audio capture/playback adapters | `src/core/audio.cpp` | Device adapter implementation; does not establish end-to-end media transport acceptance |
| STUN Binding requests and mapped-address parsing | `src/core/ice.cpp` | STUN discovery helper only; not a complete ICE agent |
| Desktop GUI and bilingual UI assets | `app/`, `docs/screenshots/`, `tests/text_test.cpp` | Desktop application evidence; not a Koronos-native compositor or OS text-stack acceptance |
| Linux and desktop packaging definitions | `packaging/`, `.github/workflows/` | CI packaging is not equivalent to signed/notarized, device-tested distribution |

## Not implemented or not accepted

- **Full ICE:** no complete candidate-pair connectivity checks, nomination, consent freshness, ICE restart interoperability, or verified ICE state machine.
- **Signaling:** no production authenticated offer/answer and trickle-candidate signaling service is established by this tree.
- **TURN:** no TURN Allocate/Refresh/Permission/ChannelBind implementation or TURN-only relay acceptance.
- **Internet P2P calling:** VCHM UDP transport and LAN discovery do not prove direct peer connectivity across independent NATs or restrictive firewalls.
- **Video and screen sharing:** no accepted end-to-end camera/video/screen-share pipeline.
- **Android:** no Android application project, Gradle build, signed APK, or physical-device acceptance is present in this repository tree.
- **iOS:** no Xcode project, signed IPA, provisioning profile, or physical-device acceptance is present in this repository tree.
- **Release signing:** Windows signing and macOS signing/notarization are not established by packaging scripts alone.
- **External peer acceptance:** no retained evidence of two independent physical peers completing bidirectional audio/media, including TURN-only and restrictive-NAT cases.

## Important distinction: STUN is not ICE

The native `src/core/ice.cpp` code constructs STUN Binding requests and parses mapped-address responses. The implementation does not, by itself, implement ICE connectivity checks, candidate-pair nomination, authenticated TURN relay allocation, or SDP/signaling exchange. Do not report the STUN helper as a complete ICE implementation or a successful peer connection.

The existing VCHM UDP transport and broadcast/multicast discovery are useful application/networking components, but must not be represented as a substitute for ICE or TURN.

## Required acceptance evidence

1. Build the same clean source revision on Windows, Linux and macOS; retain commit SHA, compiler/toolchain versions, complete logs and test reports.
2. Implement authenticated signaling and a maintained interoperable WebRTC/ICE media transport, or document and test a complete equivalent protocol.
3. Verify host/LAN, ordinary NAT, symmetric/restrictive NAT, UDP-blocked TURN/TCP or TURN/TLS, IPv4-default policy and explicit IPv6 opt-in.
4. Retain diagnostics showing gathered candidates, candidate-pair checks, nominated pair, ICE connection state, relay use, and redacted server configuration.
5. Run two physical peers on independent networks and verify bidirectional audio, camera/video where supported, reconnect and cleanup.
6. Add Android and iOS projects with platform permission handling, reproducible builds, signing and installation tests. An iOS IPA requires the appropriate Apple signing identity and provisioning.
7. Publish checksums of the actual binaries and installers, not just the CI artifact ZIP, and smoke-test the signed packages on supported devices.

Until these gates pass, describe the product as a desktop engineering build with a custom LAN/application protocol and a STUN discovery helper—not as a production Internet P2P calling product.

## Historical gathering-timeout handling

The application can retain partial STUN results, avoid blocking the UI, and expose degraded/LAN operation when a STUN request does not complete. This is a recovery behavior for STUN discovery; it does not imply that an ICE connection was established.
