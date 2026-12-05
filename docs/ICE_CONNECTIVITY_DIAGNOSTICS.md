# ICE connectivity diagnostics and implementation contract

**Status: engineering specification; no WebRTC/ICE implementation is claimed by this document.**

## Finding from the current source

The current `VoiceConnect-P2P` default-branch README and `docs/IMPLEMENTATION_STATUS.md` describe a C++17 identity/core foundation and explicitly list NAT traversal as not implemented or verified. The current CMake target builds a native C++ core; its networking source uses IPv4 UDP/TCP sockets and does not expose an ICE agent, SDP offer/answer exchange, STUN binding transactions, TURN allocations, or trickle-ICE signaling.

Consequently, the browser/WebRTC error **“ICE gathering timed out. Check network access and retry.”** cannot be fixed by changing the current UDP discovery socket alone. First identify which runtime emits the error (browser UI, Electron renderer, native WebRTC backend, or remote signaling service). Do not label UDP broadcast discovery as ICE.

## Required implementation path

1. **Transport adapter**
   - Define a transport interface independent of UI and signaling.
   - Use a maintained WebRTC implementation for audio/video/data (for example libwebrtc or a platform-supported WebRTC SDK); keep the existing C++ UDP discovery protocol as an optional LAN-discovery adapter, not as a substitute for ICE.
   - Use IPv4 by default. Enable IPv6 only when explicitly selected by the user; pass the selected address-family policy to the ICE agent and show it in diagnostics.
2. **ICE configuration**
   - Accept user-configurable STUN and TURN URIs and persist them locally.
   - Validate URI scheme, host, port, transport, and credential presence before creating a peer connection.
   - Never ship embedded TURN passwords or assume public STUN alone can traverse symmetric NAT or restrictive firewalls.
   - Prefer authenticated TURN over TLS/TCP (commonly port 443 where the operator supports it) as a relay fallback; support UDP/TCP relay transports according to server capability.
3. **Gathering and signaling**
   - Register ICE candidate, candidate-error, gathering-state, ICE-connection-state, and overall connection-state handlers before creating offers.
   - Support both trickle ICE and non-trickle SDP. In trickle mode, send every candidate and an explicit end-of-candidates marker through authenticated signaling; buffer remote candidates until the remote description is installed.
   - In non-trickle mode, wait for `iceGatheringState === "complete"` with a bounded deadline, then read the final local description. Do not wait forever for a candidate event that may never fire.
   - A gathering deadline is not the same as an ICE connection deadline. Report them separately and preserve candidates gathered before a deadline.
   - On timeout, show the gathering state, elapsed time, candidate counts by type/family/protocol, candidate errors, selected network interface, configured ICE servers (redacting credentials), and whether a TURN relay candidate was obtained.
4. **Recovery and retries**
   - Retry only after classifying the failure: DNS/URI error, blocked STUN, no usable interface, firewall/UDP restriction, TURN authentication/availability, or signaling failure.
   - Offer an explicit ICE restart and a relay-only diagnostic mode. Apply exponential backoff with a small bounded retry count; do not create an unbounded loop.
   - Never report “connected” until the peer connection reports a connected/completed ICE state and media/data-channel checks pass.
5. **Privacy and safety**
   - Do not scan arbitrary public IP ranges. Peer discovery must use explicit contacts, consented LAN discovery, or configured bootstrap services.
   - Do not expose private candidate addresses in public logs or analytics. Make diagnostic export opt-in and redact TURN credentials, tokens, and account identifiers.

## Acceptance tests

- IPv4 host-to-host on one LAN succeeds without STUN.
- IPv4 across ordinary NAT succeeds when STUN can discover server-reflexive candidates.
- Symmetric/restrictive NAT succeeds through an authenticated TURN relay.
- UDP-blocked network exercises TURN TCP/TLS fallback when supported.
- IPv6 remains disabled by default and works only after explicit opt-in on dual-stack hosts.
- DNS failure, invalid URI, missing TURN credentials, unreachable STUN/TURN, candidate-error, and gathering deadline each produce a distinct actionable message.
- Trickle and non-trickle negotiation both exchange end-of-candidates correctly.
- No test passes merely because ICE gathering completed; a peer-to-peer or relayed connection and bidirectional media/data verification are required.
- Network changes trigger a bounded ICE restart and do not leave stale peer connections or microphone/camera tracks running.

## Release gate

Do not publish Windows EXE/MSI, Linux packages, or a macOS bundle as a working calling product until real two-peer tests pass on all three platforms, including camera/microphone permission handling, NAT traversal, TURN relay, contact persistence, and signed package smoke tests. Keep the DXSDK 9 VoiceConnect sample as a historical Windows reference; it does not provide a modern cross-platform WebRTC/ICE implementation.
