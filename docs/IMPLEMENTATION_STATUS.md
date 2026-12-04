# VoiceConnect implementation status

## Implemented in repository
- Portable C++17 UUIDv4 generation, canonical UUID validation, and GUID-suffixed display nicknames (core).
- CMake build and focused identity test.

## Not implemented or not verified
- Account/contact persistence, avatar/photo storage, contact exchange.
- UDP voice transport, audio capture/playback, NAT traversal, peer/server/lobby discovery.
- GUI and GUI reference-image integration.
- DirectX/OpenGL rendering backends.
- Windows EXE/MSI, Linux packages, macOS app bundle.
- CI builds, signing, installers, downloadable release assets.

Discovery must be bounded and consent-aware: local-network discovery should be opt-in, and internet discovery requires configured bootstrap/relay services or known peers. No arbitrary public address-space sweep is implemented.
