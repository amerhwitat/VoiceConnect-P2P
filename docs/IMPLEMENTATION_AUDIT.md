# VoiceConnect P2P implementation audit (2026-12-04)

## Repository state

The repository currently contains only `.gitignore`, `LICENSE`, `README.md`, `app/assets/icon.png`, and `docs/PROTOCOL.md`. The documented `core/`, GUI entry point, packaging scripts, and CI workflows are not present in the tracked tree. Therefore the feature list in README is a target specification, not evidence of an implemented or tested application.

A related implementation search in `amerhwitat/ChimeraIIOS` found:
- `voice/cpp/src/voiceconnect.cpp`: clean-room POSIX UDP/PCM16 transport; not a DirectX/OpenGL GUI and not a complete cross-platform client.
- `desktop/aurora-shell/assets/apps-voiceconnect.js`: Aurora shell UI integration; its own comments state no network stack is claimed.
- `userspace/bin/voiceconnect-broker`: desktop call/transport state broker.

## Reference

The legacy DXSDK 9 VoiceConnect sample is documented at:
http://doc.51windows.net/Directx9_SDK/play/samps/voiceconnect.htm

Treat it as behavioral/API history only. DirectPlay Voice is deprecated; do not copy legacy code or imply binary compatibility. The modern implementation should use a portable C++ core and explicit audio/network/render adapters.

## Work plan and acceptance gates

1. **Establish buildable source**: C++ core, GUI, test harness, CMake presets, and dependency/license inventory.
2. **Core correctness**: GUID account identity, local account/contact persistence, validated import/export, configurable ports, safe peer/contact exchange, and transport tests.
3. **Discovery**: explicit opt-in LAN discovery and configurable bootstrap/relay infrastructure. Do not scan arbitrary public IP ranges or claim “all internet peers”; discovery requires reachable peers or known bootstrap services. Respect firewall/NAT constraints.
4. **GUI**: wire every control to a real operation or disable it with an explanation; add keyboard/accessibility coverage and automated interaction tests. Apply supplied reference images once available.
5. **Rendering/audio**: OpenGL backend where supported; DirectX backend on Windows; software fallback. Audio backends must be implemented and tested separately.
6. **Packaging**: Windows EXE and MSI, Linux packages, and macOS app bundles built on native/appropriate CI runners, with signing/notarization where credentials and platform requirements permit.
7. **Release**: publish versioned assets only after CI passes and artifacts are verified.

## Current status

No executable, installer, MSI, Linux package, or macOS app bundle is currently present in this repository. No release download links are available yet. The GUI reference image was not attached to the request visible for this audit.
