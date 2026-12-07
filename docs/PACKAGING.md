# Packaging and installation

## Linux

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVOICECONNECT_BUILD_APP=ON
cmake --build build
ctest --test-dir build --output-on-failure
cd build && cpack
```

Produces `voiceconnect-p2p-<version>-Linux-<arch>.deb` and `.tar.gz`.
When `rpmbuild` is available an RPM is produced as well; the spec is also kept
at `packaging/rpm/voiceconnect-p2p.spec` for `rpmbuild -ba`.

Install: `sudo dpkg -i voiceconnect-p2p-0.2.0-Linux-x86_64.deb` (or
`sudo rpm -i ...rpm`). Assets land in `/usr/share/voiceconnect/assets`, the
binary in `/usr/bin/voiceconnect`, plus a desktop entry and icon.

Runtime dependencies: `libc6`, `libstdc++6`, `libgl1`, `libglfw3`.

## Windows (MSI + portable ZIP)

On Windows Server / Windows 10+ with Visual Studio 2022 (C++ workload), CMake
3.20+ and optionally WiX Toolset 3.14:

```
powershell -ExecutionPolicy Bypass -File packaging\windows\build-msi.ps1
```

or manually:

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DVOICECONNECT_BUILD_APP=ON
cmake --build build --config Release
cd build
cpack -C Release -G ZIP
cpack -C Release -G WIX
```

The MSI performs a per-machine install into `Program Files\VoiceConnect P2P`,
creates Start Menu and Desktop shortcuts, and registers an upgrade GUID.
`packaging/windows/voiceconnect.wxs` is a hand-authored fallback for
`candle`/`light` when CMake packaging is not used. No MSI or EXE is produced on
Linux — Windows artifacts come from the `windows` CI job.

## macOS (.app + DMG)

```
packaging/macos/build-dmg.sh
```

Builds an `.app` bundle (`app.voiceconnect.p2p`, deployment target 11.0) with
microphone, camera and local-network usage descriptions, then a compressed DMG
via CPack `DragNDrop`. Distribution outside a developer machine requires an
Apple Developer ID certificate and notarisation; neither is automated here.

## CI

`.github/workflows/release.yml` builds and packages all three platforms on
push/PR:

| Job | Artifacts |
| --- | --- |
| linux | `.deb`, `.tar.gz`, Xvfb-rendered UI screenshot |
| windows | `.msi` (when WiX is present), `.zip` |
| macos | `.dmg` (informational: macOS runner minutes are account-dependent, the job is marked non-blocking) |

## Uninstall

- Linux: `sudo apt remove voiceconnect-p2p`
- Windows: Apps & Features → VoiceConnect P2P
- macOS: drag the app to the Trash; profile data lives in
  `~/Library/Application Support/VoiceConnect`
