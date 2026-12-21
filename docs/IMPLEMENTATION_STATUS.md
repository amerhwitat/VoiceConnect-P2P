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

`ICE gathering timed out. Check network access and retry.` was a terminal
state produced by a single short-deadline STUN query. Gathering is now
incremental, never blocks the UI, degrades to LAN/direct mode and retries with
backoff. See [ICE_NAT_TRAVERSAL.md](ICE_NAT_TRAVERSAL.md).


## Window and HTTP transport

- Minimize, maximize and restore are wired through GLFW and the custom title bar.
- HTTP GET, JSON POST and HEAD are supported over direct, HTTP CONNECT and SOCKS5 paths.
- HTTPS uses optional OpenSSL with certificate and hostname verification.
- The HTTP helper is not a public relay. End-to-end discovery/voice fallback requires a compatible authenticated signaling and TURN/TLS relay service.
- The opt-in smart profile now trains and persists a small RNN for next-event-category prediction. It is not an LLM and does not generate language.

