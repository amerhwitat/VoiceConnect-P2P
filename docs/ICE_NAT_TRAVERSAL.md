# ICE / NAT traversal

## The failure that was fixed

Earlier builds surfaced a blocking banner:

> ICE gathering timed out. Check network access and retry.

It came from a single STUN query with a short deadline. Any host behind a
filtered network, a link-local-only link, or a machine without a public STUN
server reachable ended up in a terminal error state, and the user had no way to
continue except restarting. The session never fell back to LAN/direct calling.

## Current behaviour

`src/core/ice.{h,cpp}` implements bounded, incremental gathering:

| Phase | What happens |
| --- | --- |
| `Gathering` | Host candidates are published immediately from every usable interface. STUN Binding requests are sent to all configured servers in parallel, with a 500 ms retransmit (STUN RTO) and a 1.2 s per-round budget. |
| `Ready` | At least one XOR-MAPPED-ADDRESS was returned: public IP, mapped port and NAT class are published. |
| `Degraded` | No server-reflexive candidate, but the host still has a usable interface. LAN/direct calling remains active and gathering is retried in the background with backoff (4 s, 8 s, 16 s, capped at 30 s). |
| `Failed` | Only reachable when there is no usable interface at all; the detail says which adapter check to perform. |

Rules that remove the dead end:

1. **Gathering never blocks the UI.** The agent runs on its own thread; the
   status struct is a snapshot.
2. **Partial results are kept.** A timeout never discards host candidates.
3. **Failures degrade, they do not stop.** `Degraded` still sends and receives
   on the LAN; the retry countdown is exposed to the UI.
4. **Retry is explicit and automatic.** The *Retry* button calls
   `Engine::retryIce()`; backoff retries continue without user action.
5. **Diagnostics name the cause.** Link-local-only addressing reports
   `No routable address (link-local 169.254.x.x/fe80:: only) ...` instead of a
   generic timeout.

## NAT classification

The agent compares mappings returned by multiple STUN servers:

| Observation | Classification |
| --- | --- |
| mapped address equals the local address and port | `open` |
| same mapping on every server, mapped port equals the local port | `cone` |
| same IP, different ports | `restricted-cone` |
| different mapping per server | `symmetric` |
| no response | `blocked` |

`port_preserving` is reported separately because it determines whether the
advertised voice port is reachable through the mapping.

## Addressing policy

Addressing is IPv4-first by design:

- `localInterfaces()` enumerates both families, sorts routable addresses before
  link-local, and IPv4 before IPv6.
- `resolveHost()` returns IPv4 answers only when any exist; IPv6 answers are
  returned when no IPv4 address is available (or when explicitly requested).
- ICE gathers IPv6 only when the host has no routable IPv4 address, or when the
  user selects `IPv6 only`.
- Discovery broadcasts and subnet sweeps are IPv4-only (IPv6 has no broadcast).
  The transport socket is dual-stack, so unicast IPv6 peers still work.
- `Settings::ip_family` is `ipv4` (default), `ipv6` or `auto`.

## Configuration

Settings → Network:

- **STUN servers** — one per line, `host:port` or `stun:host:port`.
  Defaults: `stun.l.google.com:19302`, `stun1.l.google.com:19302`,
  `stun.cloudflare.com:3478`.
- **TURN relay** — stored and reported; relay allocation is not implemented.
  TURN-only operation behind restrictive firewalls remains an open item.
- **Signaling URL** — optional. The previous hard-coded
  `wss://signal.voiceconnect.app` default pointed at a domain that does not
  resolve and is no longer used.

## Verification

- `tests/core_test.cpp` covers STUN message construction, XOR-MAPPED-ADDRESS
  decoding (IPv4), transaction-id validation, truncated datagrams, server-spec
  parsing (including bracketed IPv6), candidate priority ordering, NAT
  classification and the IPv4-first resolution policy.
- A live host without a DHCP lease now reports `Degraded` with a specific
  reason and keeps two host candidates — covered in the manual check below.

```
$ ./build/voiceconnect --screenshot out.png --demo --no-engine   # UI only
$ tesseract out.png - | grep -i ice                              # status strip
```

## Remaining work

- TURN allocation (`Allocate`/`CreatePermission`/`ChannelBind`) and relay
  candidates.
- ICE connectivity checks (STUN binding requests to peer candidates) and
  nomination; today the agent publishes candidates and the mapped endpoint,
  while media continues over the VCHM UDP transport.
- Trickle ICE exchange inside the presence packet (protocol v2).


## Candidate checklist foundation (2026-12-13)

`src/core/ice_checklist.{h,cpp}` now provides a tested candidate-pair scheduler:
- RFC-style candidate-pair priority calculation using controlling/controlled priorities;
- pair deduplication and address-family compatibility;
- Frozen, Waiting, InProgress, Succeeded and Failed states;
- per-foundation thawing and bounded check timeout transitions;
- controlling-side nomination and controlled-side peer nomination;
- selected-pair query and consent freshness expiry.

This module does **not** send authenticated STUN connectivity checks, process peer responses, exchange trickle candidates, or select the VCHM media socket. It is a deterministic checklist state component awaiting a real RFC 8445 STUN transaction adapter and signaling integration. A unit test that advances this state model is not a network ICE acceptance test.

## TURN credential service template

The rendezvous service now has a protected `POST /v1/turn-credentials` endpoint that issues short-lived coturn REST credentials from a server-side shared secret. `services/turn/compose.yaml` provisions coturn with long-term shared-secret auth, TLS listener, a bounded UDP relay port range and restrictions against loopback/multicast peers.

The template is not deployed. The native C++ agent still does not implement TURN Allocate, Refresh, CreatePermission, ChannelBind or relayed packet I/O. Relay-only connectivity remains unaccepted.
