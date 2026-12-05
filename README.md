# VoiceConnect P2P

Cross-platform peer-to-peer voice and messaging project. The repository now contains a portable C++17 engine and a first native desktop shell; see [implementation status](docs/IMPLEMENTATION_STATUS.md) and [implementation audit](docs/IMPLEMENTATION_AUDIT.md) for exact scope and verification boundaries.

## Current C++ implementation

- Portable C++17 core: GUID identities, JSON persistence, account/contact store, configurable UDP ports, UDP framing, known-peer and configured-bootstrap discovery, lobby announcements, chat, and a miniaudio capture/playback adapter.
- Core integration tests include two local engines exercising discovery, chat, contact exchange, and lobby discovery.
- Native Dear ImGui + GLFW desktop shell with OpenGL on Windows/Linux/macOS and a Windows Direct3D 11 renderer target. Profile, contacts, ports, discovery, lobby, call and chat controls invoke the engine/store APIs. Microphone capture is disabled until the user explicitly enables it.
- Dear ImGui's GLFW platform backend is vendored alongside the existing OpenGL and Direct3D 11 renderer backends.
- CI builds the native GUI and packages on Windows, Linux and macOS.

## Build

Dependencies: CMake 3.20+, C++17 compiler, OpenGL development libraries, GLFW 3.3+ (or network access for CMake FetchContent), and platform audio development dependencies where required.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVOICECONNECT_BUILD_TESTS=ON -DVOICECONNECT_BUILD_APP=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
cmake --build build --config Release --target package
```

CMake packages the native app as MSI (WiX), EXE installer (NSIS), and ZIP on Windows; DEB/TGZ on Linux; and DMG/TGZ on macOS. These are unsigned CI packages unless a platform signing/notarization process is configured.

## Renderer and legacy DXSDK reference

The native GUI uses OpenGL across Windows/Linux/macOS and includes a Windows Direct3D 11 renderer target using GLFW's Win32 HWND and Dear ImGui's D3D11 backend. The Windows D3D11 target compiled, passed core/network tests, and packaged successfully in [CI run 47426518039](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47426518039). Physical Windows GPU/audio runtime testing remains outstanding. The separate Electron implementation in [amerhwitat/test](https://github.com/amerhwitat/test/tree/feat/voiceconnect-p2p-camera/voiceconnect-p2p) contains Windows Direct3D 11 and OpenGL build configurations.

The DXSDK 9 VoiceConnect sample is a behavioral reference, not code to copy. DirectPlay Voice is deprecated and unavailable on modern Windows; new implementations use the portable engine and modern audio/network/render adapters. See the [DXSDK VoiceConnect sample documentation](https://documentation.help/DirectPlay/tutorial8_voice.htm) for historical session/voice behavior. Microsoft documents that DirectPlay Voice was removed from Windows Vista and that the legacy DirectX SDK is end-of-life; new Windows development should use the Windows SDK. See [DirectX 9 FAQ](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/directx-9-frequently-asked-questions) and [Where is the DirectX SDK?](https://learn.microsoft.com/en-us/windows/desktop/directx-sdk--august-2009-).

## Discovery and network limits

Peer discovery is limited to enabled local-network discovery, configured bootstrap servers, and user-known peers. The client does not scan arbitrary public IPv4 space. Internet reachability requires reachable bootstrap/signaling/relay infrastructure and suitable NAT/firewall paths; no application can discover or connect to every internet peer automatically.

The current C++ UDP transport is not ICE/STUN/TURN and is not accepted for reliable Internet calls. The camera/video-capable WebRTC implementation is currently in the separate [Electron client](https://github.com/amerhwitat/test/tree/feat/voiceconnect-p2p-camera/voiceconnect-p2p). See [native WebRTC/NAT traversal parity and acceptance](docs/WEBRTC_NAT_TRAVERSAL_PARITY.md) before treating the C++ desktop as feature-equivalent.

## Release status

CI produces per-platform build artifacts when the workflow completes. A CI artifact is not a signed public release. Authenticode, Apple signing/notarization, reproducible release checksums, multi-network peer acceptance, and independent UI review remain release gates. No public versioned release is claimed until those gates are satisfied.
