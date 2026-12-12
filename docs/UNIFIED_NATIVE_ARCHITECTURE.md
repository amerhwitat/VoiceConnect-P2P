# VoiceConnect P2P — unified native C++ architecture

**Integration branch:** `integration/native-cpp-unified-20261212`  
**Baseline:** current native C++ mainline plus the open known-peer startup fix from PR #20.  
**Purpose:** consolidate the capabilities developed across the native repository, its historical feature branches, and the separate browser/Electron reference implementation into one auditable native C++ product.

## Product rule

The shipping desktop client is a native C++ application. The existing C++17 core and GLFW/OpenGL/Dear ImGui desktop are the baseline; browser/Electron implementations are feature references and protocol-behaviour references, not runtime dependencies. No Python, Electron, or browser wrapper may be required to launch the native desktop app. Mobile clients may use platform shells, but the shared protocol, identity, security, and transport logic should remain in portable C++ wherever the platform permits.

## Target architecture

```
Native UI (Dear ImGui; OpenGL renderer; Direct3D 11 renderer; future Vulkan)
        |
Application / View-model layer (Call, Identity, Contacts, Devices, Chat, Network)
        |
Use-case services (consent, permissions, call lifecycle, room/lobby, profile)
        |
Core domain (GUID identity, VCHM protocol, contacts, rooms, messages, peer state)
        |
Transport abstraction
  |-- LAN / UDP discovery and media
  |-- ICE host + server-reflexive candidates
  |-- STUN validation
  |-- TURN allocation / permissions / channel binding
  |-- Signaling WebSocket (authenticated rendezvous)
  |-- Optional trusted directory federation
        |
Platform adapters (Winsock / BSD sockets, CoreAudio / WASAPI / ALSA,
                  camera capture, screen capture, keychain/DPAPI/libsecret)
        |
Persistence (encrypted settings, peer memory, opt-in profile, call metadata)
```

## Consolidation modules

| Module | Responsibility | Acceptance condition |
|---|---|---|
| `identity` | GUID identity, device identity, key storage and rotation | stable identity across restart; private keys protected by OS keystore |
| `protocol` | VCHM framing, version negotiation, payload validation | malformed, oversized, truncated and replayed messages rejected |
| `network` | IPv4-first/dual-stack interfaces, DNS and socket policy | deterministic IPv4 preference with explicit IPv6/auto modes |
| `discovery` | LAN discovery and configured-peer resolution | first configured-peer resolution runs immediately; refresh/backoff is bounded |
| `ice` | host/server-reflexive/relay candidates, checks, nomination and restart | two physical peers connect on independent networks; relay-only test passes |
| `signaling` | authenticated WebSocket rendezvous, reconnect, liveness and backpressure | authenticated session, bounded reconnect, heartbeat and server-side authorization |
| `directory` | explicitly trusted federation and opt-in searchable profiles | no profile/IP disclosure without consent; revoke takes effect; hub trust is explicit |
| `media/audio` | capture/playback, jitter buffers, codec negotiation and device selection | sustained bidirectional audio under loss/jitter; device hotplug tested |
| `media/video` | camera capture and encoding | camera permission, encode/decode and two-peer test |
| `media/screen` | screen/window capture and encoding | explicit share consent, stop/revoke, capture permissions |
| `chat` | text, emoji, history and delivery acknowledgement | offline/online send, bounded queue and persistence tests |
| `contacts` / `rooms` | contact exchange, lobbies, room membership | authorization and membership changes tested |
| `peer-memory` | persistent peer metadata and opt-in local smart profile | opt-in only, export/delete controls, encrypted at rest |
| `proxy` | explicit proxy routing and proxy health | direct and proxy paths tested; no silent bypass |
| `ui` | unified native workspace, responsive controls, Arabic/English | every visible control has an action and automated interaction coverage |
| `render` | OpenGL baseline; Direct3D 11 renderer on Windows; renderer abstraction | same UI behaviour and screenshot tests per renderer |
| `packaging` | Linux DEB/TGZ/RPM, Windows MSI/ZIP, macOS app/DMG | clean install, launch, upgrade and uninstall tests |
| `mobile` | Android/iOS companion shells around shared native core | real device builds and call acceptance; no simulated feature claims |

## UI consolidation

The native workspace should retain the approved four-region information architecture: identity/profile and contacts; active room/call and participants; chat; network/audio/device routing. Settings include Network, Audio, Devices, Appearance, Privacy, and Advanced. English and Arabic remain first-class languages with correct shaping, bidirectional text, keyboard navigation, and mirrored layout.

All actions must have observable success/failure states. A disabled feature must be visibly disabled with a reason; a control must never be a decorative button that silently does nothing.

## Renderer policy

OpenGL is the cross-platform baseline already present in the native app. Direct3D 11 is a Windows renderer backend candidate from the separate desktop work. Implement a renderer interface and keep UI/domain code renderer-neutral. Do not add a fake DirectX implementation: Direct3D 11 must compile and render the same interaction suite before it is labelled supported. macOS uses the native OpenGL-compatible path only where supported by the deployment target; use Metal via a separately verified backend if OpenGL constraints require it.

## Security and privacy invariants

- No automatic calls, microphone/camera activation, screen capture, or profile publication.
- Calls, media permissions, directory listing, federation, and screen sharing require explicit user consent.
- Do not ship hard-coded credentials, tokens, TURN secrets, or production endpoints.
- Signaling and directory hubs are explicitly configured and authenticated; trust is not inferred from DNS or a hostname.
- Validate message lengths, protocol versions, identity bindings, authorization, replay windows and rate limits.
- Peer memory and smart profiles are opt-in, local-first, exportable and deletable.
- Keep the loopback-only development origin guard in the browser reference service; do not broaden it to arbitrary hostnames.
- Preserve existing releases and historical branches. Integrate through this branch and reviewable PRs; do not rewrite history.

## Current known baseline limits

The mainline README documents TURN allocation and ICE connectivity checks/nomination as not implemented; media currently uses the VCHM UDP transport. Video and screen sharing are also listed as not implemented in the native application. The separate browser/Electron implementation has additional WebRTC and service capabilities, but those are not proof that the native C++ client has them. Code signing, production deployment, external-network acceptance, and independent security review remain separate gates.

This document is an architecture and migration contract, not a claim that every module is already implemented.
