# VoiceConnect implementation status (2026-12-04)

## Present in the C++ repository

- C++17 engine, JSON parser, GUID generation, local account/contact/settings/history persistence.
- UDP peer discovery, configurable ports, known peers, configured bootstrap targets, lobby announcements, chat, contact cards and voice packet framing.
- miniaudio device enumeration and capture/playback adapter.
- Core tests for identity/framing/store, proxy negotiation and two-engine local discovery/chat/contact/lobby exchange.
- Dear ImGui 1.93.2 WIP sources with OpenGL and D3D11 renderer backends; CMake builds OpenGL on all three desktop platforms and a D3D11 target on Windows.
- Native GLFW/OpenGL GUI shell with profile, contacts, network port, discovery, lobby, peer call and chat controls.
- Cross-platform CI workflow for native GUI/core build, tests and CPack packages on Windows, Linux and macOS.

## Not yet implemented or not verified

- Physical Windows GPU/audio runtime testing remains outstanding; CI compiled, tested and packaged the native D3D11 target on Windows.
- Avatar/photo picker and native profile image pipeline.
- Contact-card authentication, encrypted UDP voice/media, production Opus codec and robust NAT traversal. The current C++ UDP call path has no ICE/STUN/TURN or DTLS-SRTP.
- Internet-wide discovery. Discovery is limited to opt-in LAN, configured bootstrap and known peers; global discovery requires maintained service infrastructure and cannot be a blind public-IP scan.
- WebRTC camera/video parity with the Electron client. See [WEBRTC_NAT_TRAVERSAL_PARITY.md](WEBRTC_NAT_TRAVERSAL_PARITY.md) for the required implementation and physical network acceptance sequence.
- Physical microphone/speaker, two-device/two-network call acceptance and independent interoperability tests.
- Verified native C++ Windows MSI/portable EXE, Linux AppImage/DEB and macOS signed/notarized release packages.
- Signed public release and downloadable permanent release assets.

## Verification policy

The CI workflow must pass on the current branch head before treating native packages as build verified. Unsigned CI artifacts are previews, not production releases.
