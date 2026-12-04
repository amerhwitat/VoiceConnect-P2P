# VoiceConnect P2P

Cross-platform peer-to-peer voice chat with lobby/room discovery, GUID-based
identities, contact exchange, and pluggable render backends (OpenGL / DirectX /
software).

![VoiceConnect P2P](app/assets/icon.png)

## Features

- **True P2P voice** — UDP transport with CHMV-compatible VCHM v1 framing,
  PCM16 audio, latency/jitter monitoring. No central voice server required.
- **Hardware-parallel discovery** — the discovery engine uses every CPU core
  (thread pool sized to `hardware_concurrency()`) to sweep:
  - LAN broadcast + multicast `239.255.42.99`
  - every local subnet (x.x.x.1-254) in parallel
  - known peers list (user-stored IPs/domains)
  - internet bootstrap servers (configurable)
  Finds peers, servers, and lobbies/rooms and keeps a live cache.
- **GUID identities** — every account gets a unique GUID; nicknames are
  `Name#<guid8>` so they are collision-free. Avatars: photo (imported) or
  generated identicon derived from the GUID. Accounts are stored locally.
- **Contacts** — store known users' GUID, nickname, avatar, IP/port; import and
  export contact cards; live contact exchange with peers and servers over UDP.
- **Configurable ports** — voice, discovery, lobby and IPC ports are all
  user-changeable in Settings.
- **Render backends** — visualization canvas runs on:
  - **DirectX 11** (Windows, native D3D11)
  - **OpenGL 3.3** (Windows/Linux/macOS)
  - **Software rasterizer** (always available fallback, CPU, thread-parallel)
  selected automatically or manually in Settings.
- **Professional GUI** — dark theme, contacts sidebar, call canvas, lobby
  browser, self-test panel, event log.
- **Cross-platform** — Windows (exe/MSI), Linux (deb/portable), macOS (app
  source build + CI).

## Repository layout

```
core/        C++17 engine (transport, discovery, identity, contacts, render backends)
app/         PySide6 GUI application
packaging/   PyInstaller specs, WiX MSI, dpkg, CI scripts
docs/        PROTOCOL.md (wire + IPC spec)
.github/     CI workflows building all platforms
```

## Build — engine (C++17)

```bash
cd core
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/voiceconnect-engine --help
```

## Run — GUI

```bash
pip install PySide6
python app/main.py
```

The GUI auto-launches the engine daemon and communicates over the IPC protocol
(docs/PROTOCOL.md §4). If no engine binary is present, the GUI runs in
degraded mode with a clear indicator.

## Packaging

| Target      | Artifact                                             | How |
|-------------|------------------------------------------------------|-----|
| Windows exe | `dist/VoiceConnect-Setup-x64.exe` (PyInstaller)      | `packaging/build_windows.sh` / CI |
| Windows MSI | `dist/VoiceConnect-x64.msi` (WiX/wixl)               | `packaging/build_msi.sh` / CI |
| Linux       | `dist/voiceconnect_amd64.deb` + portable tar.gz      | `packaging/build_linux.sh` |
| macOS       | `VoiceConnect.app`                                   | `packaging/build_macos.sh` / CI |

## License

GPL-3.0
