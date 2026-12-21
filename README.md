# VoiceConnect P2P

[![build-and-package](https://github.com/amerhwitat/VoiceConnect-P2P/actions/workflows/release.yml/badge.svg)](https://github.com/amerhwitat/VoiceConnect-P2P/actions/workflows/release.yml)

Cross-platform peer-to-peer voice, text chat, presence and room discovery with
a native desktop UI, IPv4-first ICE/STUN NAT traversal and English/Arabic
localisation.

![VoiceConnect P2P](app/assets/icon.png)

![Desktop UI](docs/screenshots/showcase-en.png)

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
- Video capture/encoding and screen sharing (buttons are wired to the engine
  call path, media is voice-only).
- Public release assets: no binaries are published from this working tree.

The legacy DXSDK 9 VoiceConnect sample remains a historical reference:
http://doc.51windows.net/Directx9_SDK/play/samps/voiceconnect.htm


## Window controls, proxies and relay transport

The GLFW desktop window now has minimize, maximize and restore controls across
the shared desktop build. The custom title bar remains draggable while restored.

The core offers HTTP/1.1 GET, JSON POST and HEAD over direct, HTTP CONNECT and
SOCKS5 connections. HTTPS is available when OpenSSL is detected and validates
both the certificate chain and hostname; there is no plaintext downgrade.

These HTTP methods are transport primitives, not a hosted peer relay. Actual
peer discovery and voice fallback through a restrictive proxy require a
compatible authenticated signaling service and TURN-over-TLS relay endpoint
configured by the operator. HTTP requests cannot transparently carry arbitrary
UDP voice streams. Use only proxies and relay endpoints you are authorized to
use.

The opt-in local smart profile is still aggregate usage counters, not an RNN
or LLM. A genuine local language model needs trained weights and an inference
runtime; no model is represented as trained or bundled here.
