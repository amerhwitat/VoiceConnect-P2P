# VoiceConnect repository survey (2026-12-04)

## Search scope and findings

- `amerhwitat/VoiceConnect-P2P`: project scaffold plus newly added portable UUID identity core. No GUI, network engine, render backend, or packaging implementation is tracked yet.
- `amerhwitat/test`: repository search and code search for VoiceConnect/DirectX/OpenGL returned no matching implementation.
- `amerhwitat/general`: repository search and code search for VoiceConnect/DirectX/OpenGL returned no matching implementation.
- `amerhwitat/ChimeraIIOS`: related implementation fragments:
  - `voice/cpp/src/voiceconnect.cpp`: POSIX UDP/PCM16 command-line transport; DirectX-independent, but not cross-platform and its process exits after bind.
  - `desktop/aurora-shell/assets/apps-voiceconnect.js`: Aurora shell UI; explicitly says it does not implement a network stack.
  - `userspace/bin/voiceconnect-broker`: status broker.
  - `voice/voiceconnect.json`: declares audio adapter choices, not evidence those adapters are implemented.
- No separate OpenGL or DirectX VoiceConnect client implementation was found in the searched repositories. The DXSDK 9 sample is a historical reference, not source already present in these repositories.

## Protocol corrections / implementation constraints

The IPC example for request 21 was malformed; it is corrected in `PROTOCOL.md`.
Discovery must not mean an unbounded scan of public IPv4 space. Use opt-in, rate-limited LAN discovery, known peers, and explicitly configured bootstrap/relay services. CPU concurrency should be capped and bounded by workload and network rate limits.
