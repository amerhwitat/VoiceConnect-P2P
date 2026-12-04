# VoiceConnect P2P

Cross-platform peer-to-peer voice chat project. This repository is under active
implementation; see [implementation status](docs/IMPLEMENTATION_STATUS.md) for
what is currently present versus planned.

![VoiceConnect P2P](app/assets/icon.png)

## Current implementation

- Portable C++17 identity foundation: UUIDv4 generation, canonical UUID
  validation, and GUID-suffixed display nicknames.
- CMake build definition and a focused identity test.

## Planned capabilities (not yet implemented or verified)

Voice transport and audio I/O; account/contact persistence and exchange;
bounded LAN and configured-server discovery; lobby/room support; a GUI;
DirectX/OpenGL/software rendering; and platform packaging.

## Build the current core

```sh
cmake -S core -B core/build -DCMAKE_BUILD_TYPE=Release
cmake --build core/build
ctest --test-dir core/build --output-on-failure
```

## Platform release status

No verified Windows EXE/MSI, Linux package, macOS app bundle, or downloadable
release is currently published. Packaging will be added after application
components and platform CI builds exist.

The legacy DXSDK 9 VoiceConnect sample is a historical reference only:
http://doc.51windows.net/Directx9_SDK/play/samps/voiceconnect.htm
