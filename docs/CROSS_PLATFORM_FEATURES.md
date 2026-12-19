# Cross-platform feature registry

The shared voiceconnect_core exposes a typed feature catalog for desktop
(Linux, Windows, macOS) and mobile (Android, iOS) clients. Frontends can render
the same status and explanation rather than inventing platform-specific claims.

Feature stages:
- **implemented**: core behavior is present;
- **partial**: a component exists but full end-to-end acceptance is outstanding;
- **scaffolded**: UI/model hooks exist, but the operational path is incomplete;
- **blocked**: security/integration acceptance is required before activation.

evaluateFeature() is a conservative runtime gate. It fails closed for
scaffolded and blocked features and enforces trusted-peer, explicit-consent,
secure-transport and authenticated-signaling prerequisites where declared.
It is a reusable policy API; this change does not claim every existing UI
button is already wired to it.

| Feature | Stage | Remaining boundary |
|---|---|---|
| Text chat, presence, LAN discovery | Implemented | Existing core paths |
| Voice calls | Partial | Existing VCHM path; secure ICE media integration outstanding |
| Native ICE | Partial | libjuice adapter; authenticated signaling/Engine integration outstanding |
| Secure media | Blocked | DTLS-SRTP end-to-end acceptance |
| Video, screen sharing | Scaffolded | Capture, encoding, transport, decoding/rendering |
| Group calls | Scaffolded | Multi-party media routing |
| Mobile background audio | Scaffolded | OS background modes and physical-device lifecycle |
| Relay-only connectivity | Partial | TURN allocation and external relay tests |
| Peer globe | Scaffolded | Privacy-preserving opt-in location model and UI |

The catalog is shared by all native CMake targets. Browser clients should map
the same keys to their WebRTC implementation and must not interpret a scaffolded
native feature as a browser capability.

The portable C++ test is included in CTest and requires no platform SDK or
network access.
