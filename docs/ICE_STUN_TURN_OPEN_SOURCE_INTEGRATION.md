# Open-source ICE / STUN / TURN integration

Status: **native ICE adapter and fail-closed relay-only transport policy implemented; Engine/audio call-path integration, secure media, OS credentials and external-network acceptance remain open**.

## Reuse inventory and selection

| Project | Role | License / fit | VoiceConnect decision |
|---|---|---|---|
| [libjuice](https://github.com/paullouisageneau/libjuice) | Portable C ICE agent, STUN, TURN client, SDP, candidate exchange, UDP data transport | MPL-2.0; no required third-party dependency; Linux, Windows, macOS, Android, iOS | **Selected native client engine.** Pinned to v1.7.6 via CMake FetchContent. |
| [coturn](https://github.com/coturn/coturn) | Production STUN/TURN server, relay allocations, TLS, REST shared-secret auth, optional SQL/Redis backends | BSD-style open-source project; standalone service | **Selected relay server.** Existing `services/turn` deployment template remains operator-managed. |
| [libdatachannel](https://github.com/paullouisageneau/libdatachannel) | Full native WebRTC peer connection, media transport, DTLS/SRTP and data channels; can use libjuice or libnice as ICE backend | MPL-2.0 since 0.18; needs TLS backend, usrsctp, and libsrtp for media | **Recommended next native media layer** once the signaling/session coordinator is ready; not yet integrated into this branch. |
| [libnice](https://gitlab.freedesktop.org/libnice/libnice) / [GitHub mirror](https://github.com/libnice/libnice) | Mature GLib ICE agent, STUN and TURN client, ICE-TCP and trickle ICE | LGPL-2.1-or-later OR MPL-1.1; GLib and TLS dependency surface | Alternative for GLib/GStreamer stacks; not bundled alongside libjuice to avoid two competing ICE agents. |
| [Violet](https://github.com/paullouisageneau/violet) | Lightweight STUN/TURN server based on libjuice | GPL-2.0-or-later | Reviewed but not selected for the bundled service because coturn offers the more mature operator deployment/database surface and Violet's copyleft terms need a separate distribution decision. |
| [STUNTMAN](https://www.stunprotocol.org/) | STUN server/client and RFC 5780 NAT behavior tests | Apache-2.0; not a TURN relay | Optional STUN lab and interoperability test server only. |
| [PJNATH](https://github.com/pjsip/pjproject) | ICE/STUN/TURN networking in PJSIP | Verify the exact upstream license and build options before any reuse | Candidate for a PJSIP-specific integration, not copied into the core. |
| [ice4j](https://github.com/jitsi/ice4j) | Java ICE implementation used in the Jitsi ecosystem | Apache-2.0 | Reference/interop option for JVM services; native mobile core uses libjuice. |
| [Pion ICE](https://github.com/pion/ice) | Go ICE implementation and STUN/TURN client | MIT | Reference for Go services and independent interoperability tests. |

This is a curated implementation inventory, not a claim that every implementation on the internet has been exhaustively copied. Reusing a complete maintained protocol implementation is safer than combining unrelated snippets or creating a second partial RFC implementation.

## What changed in this branch

For a complete native WebRTC media path, libdatachannel is the natural follow-on because it provides browser-compatible peer connections and DTLS/SRTP media transport while reusing libjuice or libnice for ICE. It is not included in this build yet: its TLS, SCTP and SRTP dependency graph and the native signaling/session integration need a separate reviewed implementation and platform matrix.


- Added `src/core/ice_transport.h/.cpp`, a C++ RAII adapter over libjuice's public C API.
- Adapter supports configured STUN server, multiple authenticated UDP TURN servers, local bind/port range, SDP offer/answer descriptions, trickled remote candidates, gathering completion, state/candidate/data callbacks and selected candidate reporting. `relay_only=true` filters non-relay SDP/candidates, rejects host/srflx remote candidates, and fails closed in `send()` until the selected local and remote candidate pair are both relay candidates.
- Added pinned libjuice v1.7.6 CMake FetchContent integration for the shared native core. The dependency is built static and its embedded server and upstream tests are disabled in client builds.
- Added a lifecycle/initial-state unit test.
- Existing `IceAgent` remains the current STUN Binding discovery/NAT-observation layer. `IceChecklist` remains a tested pair-state scheduler. They are not a substitute for the libjuice connectivity engine.

## Important integration boundary

The new adapter is a buildable transport API, but it is **not yet connected to the application's existing call lifecycle**. In particular:

1. Native UI and engine still need a signaling/session coordinator that exchanges SDP and trickled ICE candidates over the authenticated rendezvous WebSocket.
2. The rendezvous client must request short-lived TURN REST credentials from `POST /v1/turn-credentials`, parse every returned `iceServers` entry and pass TURN username/password to `IceTransportConfig`. Do not embed TURN passwords in source or persistent settings.
3. The current audio engine still uses its existing transport path. Do not send microphone audio through this raw ICE datagram adapter until an authenticated encrypted media layer (DTLS-SRTP or an equivalent reviewed secure transport) is connected.
4. Native core adapter data transport is not a WebRTC DataChannel, does not provide DTLS-SRTP, and does not by itself implement video/screen capture or group SFU routing.
5. The existing rendezvous service is signaling only. The coturn compose file is a deployment template, not a live relay. No public relay hostname, account or credential is supplied by this repository.
6. Physical-device tests across independent NATs, IPv4/IPv6, TURN-only policy, relay failover, mobile backgrounding and packet-loss conditions remain required.

## Credential and account model

- Operator-owned TURN host: `TURN_REALM`, `TURN_PUBLIC_IP`, `TURN_SHARED_SECRET`, TLS certificate/key, relay port range.
- Rendezvous service: `RENDEZVOUS_TOKEN`, `TURN_SHARED_SECRET`, `TURN_URLS`, allowed browser origins. Keep secrets in the deployment secret manager.
- Clients: authenticate to rendezvous using a short-lived app/session token; fetch ephemeral TURN credentials just before ICE negotiation; keep them in memory only and discard at expiry.
- TURN credentials: coturn REST username is time-bounded; password is HMAC-SHA1 over that username using the server-side shared secret. Never ship the shared secret to a client.
- Peers: directory records are opt-in hints, not verified identities. Keep fingerprint-bound trust approval and revocation; never auto-connect or auto-approve solely because a peer appears in a directory.
- Do not scrape other applications' accounts, private peer directories, credentials, candidate addresses or server access tokens. Import only publicly documented endpoints that explicitly permit public use, and make them configurable rather than hard-coded.

## Server configuration

The existing `services/turn/.env.example` is intentionally a template. Replace example values on an operator-controlled server; never commit a real `.env`.

Supported URL forms to provision include:
- `stun:hostname:3478`
- `turn:hostname:3478?transport=udp`
- `turn:hostname:3478?transport=tcp`
- `turns:hostname:5349?transport=tcp`

Do not treat the examples as public production accounts. A production TURN host needs a public/static address, correct NAT mapping, firewall relay range, TLS certificate, rate/abuse controls, capacity monitoring and credential rotation.

## Platform integration

The shared CMake core is consumed by desktop native builds and Android/iOS native builds. The libjuice adapter is compiled into that shared library target; this does not yet mean each platform's UI or call path is wired to use it.

| Target | Native adapter build path | UI/signaling/media path | Acceptance |
|---|---|---|---|
| Windows desktop | Shared CMake core + libjuice | Not yet wired to call engine | CI build and external two-peer test required |
| Linux desktop | Shared CMake core + libjuice | Not yet wired to call engine | CI build and external two-peer test required |
| macOS desktop | Shared CMake core + libjuice | Not yet wired to call engine | CI build and external two-peer test required |
| Android | JNI shared core + libjuice | Kotlin call/session integration pending | Physical Android test required |
| iOS | Objective-C++/UIKit shared core + libjuice | Swift/ObjC++ call/session integration pending | Signed IPA and physical iPhone test required |
| Browser/Electron | WebRTC `RTCPeerConnection` path | Must consume the same authenticated signaling and TURN credential endpoints | Browser interoperability test required |
| ChimeraIIOS / Aurora | Existing JS transport/config hooks plus OS integration | Must bind the shared service endpoint and UI session flow | OS-level integration test required |
| OctavianOS | OS shell integration target | Must bind shared service endpoint and UI session flow | OS-level integration test required |
| LinuxKoronos | Linux builder/native service integration target | Must bind shared service endpoint and UI session flow | Linux runtime integration test required |

## Verification checklist

- [ ] Configure and build Linux, Windows, macOS, Android and iOS with the pinned libjuice source.
- [ ] Run VoiceConnect CTest suite and libjuice's upstream test suite in a dedicated dependency-validation job.
- [ ] Test host-only, STUN server-reflexive and TURN relay candidate gathering.
- [ ] Exchange SDP and trickle candidates through the authenticated rendezvous service.
- [ ] Verify selected candidate pair and successful bidirectional payload delivery.
- [ ] Verify TURN-only policy cannot silently fall back to direct host/srflx paths.
- [ ] Verify expired credentials fail cleanly and refresh without leaking the shared secret.
- [ ] Verify no credentials, SDP, ICE passwords or private IPs are written to logs or persistent discovery cache.
- [ ] Verify peer trust/approval is required before user media or data transfer.
- [ ] Verify secure media transport before routing microphone/video payloads.
- [ ] Run physical Android/iOS devices and independent external networks; record NAT type and relay usage.
- [ ] Run relay capacity, abuse, TLS, IPv6, restart and credential-rotation tests on an operator-owned coturn deployment.

## Upstream references

- libjuice README and public C API: https://github.com/paullouisageneau/libjuice
- coturn server and TURN RFC coverage: https://github.com/coturn/coturn
- libnice API and standards: https://libnice.freedesktop.org/
- STUNTMAN: https://www.stunprotocol.org/
- RFC 8445 ICE: https://www.rfc-editor.org/rfc/rfc8445
- RFC 8489 STUN: https://www.rfc-editor.org/rfc/rfc8489
- RFC 8656 TURN: https://www.rfc-editor.org/rfc/rfc8656
- RFC 7675 ICE consent freshness: https://www.rfc-editor.org/rfc/rfc7675
