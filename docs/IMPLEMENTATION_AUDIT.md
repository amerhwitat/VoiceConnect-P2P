# Latest native desktop CI evidence — 2026-12-05

Candidate source commit: `5dc7646c27725ff6a9cde86ce365633f378a71ad`.

- [Native C++ desktop workflow #47540473888](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47540473888): PASS on Windows, macOS and Linux.
- CI artifacts: [Windows package bundle](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47540473888/artifacts/15941580689), [macOS package bundle](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47540473888/artifacts/15941327805), [Linux package bundle](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47540473888/artifacts/15941053597). These are unsigned CI artifacts with finite retention, not signed/notarized releases.
- Build/test/package CI does not establish physical GPU runtime, microphone/speaker quality, external-network calls, modern ICE/STUN/TURN parity, install/uninstall acceptance on independent machines, or production security acceptance.

The native C++ client remains a separate implementation from the Electron WebRTC client. Its NAT traversal/media parity status remains **NOT IMPLEMENTED / NOT PRODUCTION ACCEPTED** until the acceptance sequence in `WEBRTC_NAT_TRAVERSAL_PARITY.md` passes.

---

# VoiceConnect P2P implementation audit (2026-12-04)

## Repository state

The current tracked tree includes the C++17 core, account/contact store, UDP engine, miniaudio adapter, packet framing, core integration tests, Dear ImGui sources, OpenGL and Direct3D 11 renderer backends, and a newly added GLFW/OpenGL desktop shell. The earlier audit statement that only a handful of scaffold files existed was stale and has been superseded by this audit.

## Related repository survey

- `amerhwitat/test/voiceconnect-p2p`: feature-rich Electron/WebRTC client, including rooms, direct offer/answer, camera/microphone, screen share, chat, file transfer, peer identity, and Windows Direct3D 11/OpenGL package variants. Its PR #8 is open/draft and should remain unmerged until current-head and external release gates pass.
- `amerhwitat/general`: no separate VoiceConnect desktop implementation found in the inspected default-branch tree; `WorkflowStudio/collaboration/p2p` is a distinct collaboration subsystem.
- `amerhwitat/ChimeraIIOS`: POSIX UDP/PCM voice fragment, Aurora shell integration, and a broker; these are not a complete desktop client.
- `amerhwitat/VoiceConnect-P2P`: native C++ engine and the current native GUI work.

Repository search indexes for test/general/VoiceConnect-P2P were disabled or unavailable, so this is based on actual default/feature branch tree inspection, not an exhaustive semantic search guarantee.

## Current native C++ capability

- Core: account GUIDs, local JSON persistence, configurable ports, UDP discovery, peer/lobby state, chat, contact exchange, proxy TCP helper, and miniaudio device/capture/playback adapter.
- Tests: JSON/base64/GUID/framing/store tests, a local SOCKS5 proxy test, and two-engine local network discovery/chat/contact/lobby integration.
- GUI: first native desktop shell using Dear ImGui, GLFW and OpenGL. Profile save, known-contact add/remove, port changes, discovery, room host/join/leave, call/end-call and global chat controls call core methods.
- Native Direct3D 11: Windows-only target uses GLFW's Win32 HWND with Dear ImGui's D3D11 renderer backend; Windows CI compiled it, passed core/network tests and packaged MSI/NSIS/ZIP outputs in [run 47426518039](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47426518039). Physical GPU runtime validation remains outstanding.
- Voice: audio capture/playback implementation exists, but end-to-end voice quality, codec interoperability, NAT traversal, and physical-device microphone/speaker acceptance are not established by unit tests alone.
- Security: the current UDP wire format is not yet an authenticated/encrypted media transport. Do not treat the protocol's reserved encryption flag as implemented cryptography.

## DXSDK 9 VoiceConnect reference

The legacy VoiceConnect sample demonstrates DirectPlay session management plus DirectPlay Voice microphone communication. Its tutorial flow initializes the voice test/setup, creates a host/client voice session, configures transmission targets, and tears down the voice session. It is used only as behavioral history. DirectPlay Voice is deprecated and unavailable on modern Windows versions; no legacy binary/API compatibility is claimed.

## Safe discovery boundary

Discovery must remain bounded and consent-aware: opt-in LAN broadcast/multicast and known local subnet discovery, configured bootstrap servers, and explicitly saved peers. Do not scan arbitrary public address ranges or advertise "all internet peers". Internet peer discovery requires maintained reachable bootstrap/signaling services, TURN/relay capacity, rate limits, abuse controls, and operational monitoring.

## Acceptance still outstanding

- Physical Windows GPU/audio runtime testing and independent renderer review.
- GUI image matching: prior-chat VoiceConnect reference images are not available in this turn; reattach them for accurate matching.
- Avatar/photo file import and image rendering in the native shell.
- Direct contact invite/export/import UI and authenticated contact-card signatures.
- End-to-end voice tests across two physical devices on separate networks.
- Modern NAT traversal and authenticated relay/signaling interoperability.
- Linux AppImage/DEB and macOS DMG app bundle runtime tests, Windows MSI/EXE install/uninstall tests on the native C++ target.
- Authenticode, Apple signing/notarization, SBOM/license review, release checksum publication, and independent security/UI review.

A successful compile or local loopback test is not production acceptance.
