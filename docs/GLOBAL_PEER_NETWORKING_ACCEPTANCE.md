# Global peer networking acceptance

Last reviewed: 2026-12-09

## Current transport boundary

VoiceConnect desktop currently uses its own C++ VCHM UDP protocol for discovery,
presence, chat and voice. The protocol is documented in
[PROTOCOL.md](PROTOCOL.md). Its discovery engine probes local broadcast,
multicast, local subnet addresses, known peers and any user-configured
bootstrap servers. This does not create a globally reachable rendezvous
service by itself.

ICE gathering currently publishes host candidates and STUN-derived mapped
addresses. It preserves LAN/direct operation when STUN is unavailable, but it
does not yet perform peer connectivity checks and nomination. The media path
remains VCHM UDP.

## Not deployed / not interoperable

- No authenticated, internet-wide signaling/rendezvous service is deployed.
- No production WebSocket signaling endpoint is configured.
- TURN allocation, permissions, channel binding and relay candidates are not
  implemented; a TURN URL setting is not evidence of a working relay.
- VoiceConnect VCHM UDP and the Aurora browser WebRTC/WebSocket signaling
  implementation are separate protocols. They do not currently exchange
  presence, session descriptions or ICE candidates with one another.
- A configured bootstrap address is only a peer-discovery target; it is not
  equivalent to a trusted signaling backend or a TURN relay.
- No global peer discovery, cross-client interoperability or NAT traversal
  guarantee should be claimed until the shared service and end-to-end tests
  exist.

## Required implementation sequence

1. Define a versioned, transport-neutral signaling envelope with stable peer
   identity, room/session IDs, expiry, replay protection and bounded payloads.
2. Authenticate clients and authorize room membership; use TLS for transport
   and signed/short-lived session tokens. Do not put long-lived secrets in
   source, mobile APKs or public workflow artifacts.
3. Implement a signaling service with heartbeat, presence, offer/answer,
   trickle ICE, reconnect/backoff, rate limits, abuse controls and observable
   health checks.
4. Implement matching clients for the VCHM desktop engine, Android app and
   Aurora browser client, with protocol-version negotiation and explicit
   rejection of incompatible versions.
5. Implement ICE connectivity checks, nomination and consent freshness.
6. Add TURN with authenticated, short-lived credentials; verify Allocate,
   CreatePermission and ChannelBind, relay candidate selection, quotas and
   abuse/rate controls.
7. Test direct LAN, public IPv4, IPv6, symmetric NAT, carrier-grade NAT,
   blocked UDP, TURN-only, reconnect, token expiry and cross-client voice/text
   sessions. Record server and client traces against the same test session.

## Acceptance gates

- Two clients on different networks can authenticate and discover one another
  without manual IP entry.
- Presence and session signaling are encrypted, authenticated, replay-safe and
  recover after reconnect.
- ICE checks and nomination select a verified direct or relay candidate.
- TURN-only calls pass when direct UDP is blocked.
- VCHM, Android and Aurora clients pass shared interoperability vectors and
  end-to-end voice/text tests.
- Relay credentials expire and are never logged or published.
- Deployment health, latency, allocation success and failure metrics are
  observable without exposing private message contents.

Until these gates pass, report LAN/known-peer discovery and STUN diagnostics
as the implemented scope, and keep global signaling/TURN as incomplete.
