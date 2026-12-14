# VoiceConnect P2P

[![build-and-package](https://github.com/amerhwitat/VoiceConnect-P2P/actions/workflows/release.yml/badge.svg)](https://github.com/amerhwitat/VoiceConnect-P2P/actions/workflows/release.yml)

Cross-platform peer-to-peer voice, text chat, presence and room discovery with
a native desktop UI, IPv4-first ICE/STUN NAT traversal and English/Arabic
localisation.

![VoiceConnect P2P](app/assets/icon.png)

![Desktop UI](docs/screenshots/showcase-en.png)

## Visual identity and GUI icons

The desktop, Electron workspace and mobile launchers share a rounded neon camera-and-peer identity. See [the icon system](docs/BRANDING_AND_ICONS.md) for SVG source assets, UI glyphs and mobile icon generation.

## What is implemented

- **Desktop application** (C++17, OpenGL, ImGui) matching the approved
  showcase layout: network panel, global room, peers, contacts, rooms, chat
  composer, settings, status strip. See [docs/UI_GUIDE.md](docs/UI_GUIDE.md).
- **ICE/NAT discovery** with bounded gathering, partial results, background
  retry with backoff, NAT classification and diagnostics. The old blocking
  "ICE gathering timed out. Check network access and retry." dead end is gone;
  see [docs/ICE_NAT_TRAVERSAL.md](docs/ICE_NAT_TRAVERSAL.md).
- **Native ICE/TURN adapter**: libjuice v1.7.6 (MPL-2.0) is pinned as a static CMake dependency and exposed through a C++ RAII adapter for SDP, candidate gathering/trickling, authenticated UDP TURN server configuration and data callbacks. The adapter is a transport foundation, not yet the application's call transport.
- **IPv4-first addressing** for interface enumeration, DNS resolution,
  discovery and public-IP detection, with IPv6 fallback when no IPv4 route
  exists (`Settings::ip_family`).
- **Dual-stack UDP transport** for voice, discovery and lobby traffic.
- **Arabic interface**: bundled Amiri + DejaVu fonts, contextual shaping,
  lam-alef ligatures, visual RTL ordering and mirrored layout.
- **Packaging**: Debian package, tarball, optional RPM, Windows MSI/ZIP,
  macOS `.app`/DMG and a three-platform CI workflow.
  See [docs/PACKAGING.md](docs/PACKAGING.md).
- **Core**: GUID identities, VCHM protocol, store, contacts, lobbies, chat,
  audio capture/playback with jitter buffers, proxy dialing.

## Build

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVOICECONNECT_BUILD_APP=ON
cmake --build build
ctest --test-dir build --output-on-failure
./build/voiceconnect
```

Linux packages: `cd build && cpack`. Windows: `packaging\windows\build-msi.ps1`.
macOS: `packaging/macos/build-dmg.sh`.

Only the `core` target builds without a desktop toolchain:

```
cmake -S . -B build-core -DVOICECONNECT_BUILD_APP=OFF
cmake --build build-core && ctest --test-dir build-core
```

## Separate Electron/browser WebRTC client

The prior browser/Electron camera and video implementation has been restored as
a separate subproject at
[`clients/electron-webrtc`](clients/electron-webrtc/README.md). It includes a
browser WebRTC mesh client, camera/microphone and screen-share controls,
Node/WebSocket signaling, room invitations, consent-based directory/federation,
short-lived coturn REST credentials, file transfer, Electron packaging for
Windows/Linux/macOS, browser-extension scaffolds and Python/Java/C++ chat
companions. Its build and test workflow is
[`.github/workflows/electron-webrtc.yml`](.github/workflows/electron-webrtc.yml).

This is a separate browser/Electron media path. It is not yet wired into the
native C++ call transport or native `SecureChannel`, and it does not make the
native C++ application video-capable. Neither implementation is production
certified for independent-NAT/TURN-only operation until physical-device tests
pass. See [the consolidation and provenance record](docs/PAST_IMPLEMENTATION_CONSOLIDATION_2026-12-14.md).

## Open-source ICE / STUN / TURN integration

See [docs/ICE_STUN_TURN_OPEN_SOURCE_INTEGRATION.md](docs/ICE_STUN_TURN_OPEN_SOURCE_INTEGRATION.md)
for the implementation inventory, license review, selected libjuice adapter,
coturn deployment template, authenticated rendezvous TURN REST credentials,
account/peer privacy boundaries, platform matrix and remaining acceptance gates.

The selected native ICE dependency is pinned to libjuice v1.7.6 (MPL-2.0);
libnice, PJNATH, Pion ICE, ice4j and STUNTMAN are documented as alternatives or
interoperability references rather than duplicated in the binary. The current
native adapter supports UDP TURN only. Browser WebRTC can use its configured
STUN/TURN URL forms and obtains short-lived TURN credentials through the
authenticated rendezvous endpoint.

No public TURN account, shared secret, user token or private peer directory is
bundled. Operators provision their own coturn deployment and credentials. TURN
credentials are ephemeral and must not be persisted or logged.

## Verification

- `ctest` runs core protocol/store/network tests plus STUN, NAT classification,
  IPv4 policy and Arabic shaping tests.
- Headless render used by CI:

```
xvfb-run -a -s "-screen 0 1440x900x24" ./build/voiceconnect \
  --screenshot docs/screenshots/showcase-en.png --demo --frames 4 --no-engine
```

## Not implemented yet

- Application call-path integration of the new libjuice adapter, authenticated SDP/candidate signaling, TURN allocation/permission/channel lifecycle, ICE nomination and secure media; the existing audio call path still uses VCHM UDP.
- Code-signed Windows/macOS installers (CI produces unsigned artifacts).
- Video capture/encoding and screen sharing in the native C++ application; the separate Electron/browser client has its own WebRTC media implementation.
- Public release assets: no binaries are published from this working tree.

The legacy DXSDK 9 VoiceConnect sample remains a historical reference:
http://doc.51windows.net/Directx9_SDK/play/samps/voiceconnect.htm
