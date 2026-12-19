# VoiceConnect feature provenance and consolidation register

This register identifies the implementation sources that must be reconciled into the unified native C++ product. Branch existence, a passing compile, or a browser implementation is not by itself proof that a capability is implemented in the native application.

## Native C++ mainline baseline

Source: `main` at the time this integration branch was created; current PR #20 is included as the branch base.

| Capability | Mainline evidence | Native status |
|---|---|---|
| C++17 core and CMake build | `CMakeLists.txt`, `src/core/*` | present |
| OpenGL + GLFW + Dear ImGui desktop | `app/*`, `third_party/imgui/*` | present |
| GUID identity, VCHM protocol, store, contacts, lobbies and chat | README and core modules | present; verify end-to-end |
| Audio capture/playback and jitter buffers | `src/core/audio.*` | present; verify physical devices and long calls |
| UDP voice/discovery/lobby transport | `src/core/net.*`, `src/core/engine.*` | present; verify independent networks |
| IPv4-first and dual-stack policy | `src/core/ice.*`, ICE documentation | present |
| Incremental STUN gathering and NAT classification | `src/core/ice.*` | present; not equivalent to full ICE |
| Arabic/English UI and shaping | `app/text.*`, bundled fonts | present; verify full interaction/RTL |
| Linux/Windows/macOS packaging definitions | `CMakeLists.txt`, `packaging/*`, release workflow | definitions present; each artifact and install must pass |
| First configured-peer DNS resolution at startup | PR #20 branch | included in this integration base; core CI passed on Linux, Windows and macOS per PR evidence; physical peer test pending |

## Historical feature branches to reconcile

The repository has the following distinct feature/fix branches. Their changes must be reviewed and ported selectively; do not blindly merge branches that diverged from main or duplicate later fixes.

| Branch | Feature family | Consolidation action |
|---|---|---|
| `feat/authenticated-rendezvous-service-2026-12` | authenticated rendezvous/signaling service | port protocol, authentication and reconnect contracts into C++ signaling module |
| `feat/ice-connectivity-diagnostics-2026-12-05` | ICE diagnostics | preserve diagnostics model; implement native candidate-pair/phase reporting |
| `feat/native-gui-renderers-packaging-20261204` | native GUI/renderers and packaging | contains a Windows `voiceconnect-desktop-dx11` CMake target and a documented successful CI compile/package run (run 47426518039); port/reconcile target with current mainline and retain physical GPU/runtime acceptance as open |
| `feat/native-mobile-app-android-ios-2026-12` | Android/iOS client | treat as mobile companion reference; converge shared C++ core and native platform shell |
| `feat/native-mobile-app-clean-2026-12` | cleaned mobile app | compare against preceding mobile branch; prefer one maintained mobile path |
| `feat/opt-in-local-smart-profile-2026-12` | opt-in smart profile | port privacy/consent/data lifecycle to native settings and storage |
| `feat/persistent-peer-memory-2026-12` | persistent peer memory | port encrypted persistence, retention, export and deletion |
| `feat/window-proxy-rnn-transport-2026-12` | window/proxy/RNN transport work | inspect exact semantics; separate proxy routing from experimental ML logic |
| `fix/strict-stun-turn-server-port-parsing-20261207` | strict STUN/TURN parsing | port parser and negative tests |
| `fix/stun-mapped-address-validation-2026-12` | STUN mapped-address validation | port validation and malformed-response tests |
| `fix/stun-message-framing-validation-20261207` | STUN message framing | port framing/length checks and fuzz tests |
| `integration/stun-validation-and-platform-release-20261207` | STUN integration/platform release | compare all changes with main before selecting commits |
| `ci/require-verified-macos-package-20261207` | macOS package verification | require actual DMG output and install/launch evidence |
| `docs/acceptance-gap-correction-2026-12` | acceptance criteria | reconcile with this document and release gates |
| `docs/global-signaling-turn-acceptance-2026-12` | signaling/TURN acceptance | use as external acceptance contract |
| `docs/release-acceptance-2026-12-07` | release gates | reconcile with current workflow evidence |

## Separate browser/Electron reference implementation

Source: `amerhwitat/test` PR #8, “VoiceConnect P2P: production deployment automation, HTTPS signaling and coturn”. This work contains valuable behaviour and service contracts, but it is not the native C++ desktop binary.

Features described by that PR include:
- HTTPS/WebSocket signaling, reconnect, ping/pong liveness, payload validation, sender acknowledgements and slow-consumer backpressure.
- Configured trusted directory federation, opt-in directory search, IP-sharing consent, profile revocation, rate limiting and GUID-based deduplication.
- Server-issued short-lived TURN REST credentials, TURN URL validation, relay-only diagnostics and ICE restart recovery.
- WebRTC camera/microphone capture, candidate-pair diagnostics, direct-call negotiation and responsive keyboard-accessible UI.
- Windows Direct3D 11/OpenGL packages and Linux/macOS packages, plus Java/Python/C++ companion clients and browser extensions.

Port these behaviours to the native architecture only after extracting their protocol, security and test contracts. Do not copy a JavaScript implementation into the native target or label a C++ companion CLI as feature-equivalent to the full browser client.

## Cross-project integrations

ChimeraIIOS contains an Aurora VoiceConnect launcher/UI integration, a transport configuration contract and a C++ broker build hook. Those are OS integration points, not substitutes for the VoiceConnect desktop client. Keep the broker API narrow and versioned; the full native client should remain independently installable.

## Evidence states

Every row in future updates must use one of these states:

1. **Specified** — requirements and API contract documented.
2. **Ported** — implementation exists in the unified native C++ tree.
3. **Built** — target compiles on the named OS/architecture.
4. **Unit-tested** — deterministic tests pass.
5. **Integration-tested** — two independent processes/devices exercise the path.
6. **Externally accepted** — real devices and networks pass the published acceptance matrix.
7. **Packaged** — installable artifact generated and hash recorded.
8. **Released** — immutable GitHub release asset published.

Do not promote a feature to a higher state based on documentation or a different implementation language.
