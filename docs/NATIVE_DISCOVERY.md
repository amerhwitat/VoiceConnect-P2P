# Native peer, room and network discovery

## Scope and privacy

`DiscoveryModule` provides a native C++17 data and validation layer for peer/room directory records, optional public-IP observations, manually configured proxy candidates and a compact JSON context for the smart/RNN layer.

It does **not** scan arbitrary public IP ranges, enumerate strangers from unrelated websites, scrape public proxy lists, or silently route traffic through third-party VPNs. A public-IP echo service only reports the address visible to that service; it is not a peer/room directory and does not prove that the device is reachable.

All network lookups are gated by separate `consent_public_ip` and `consent_directory` flags. Directory providers must be explicitly configured HTTPS URLs. The host application injects a fetch callback that is responsible for TLS certificate validation, redirect policy, timeouts and response-size enforcement. The existing `httpGet` helper does not implement TLS, so it must not be passed as an HTTPS fetcher. No fetch callback is currently wired into the desktop engine.

## Default public-IP providers

The module ships disabled-by-consent HTTPS endpoint definitions for `https://api.ipify.org`, `https://api64.ipify.org` and `https://ident.me`.

Only valid globally routable IP observations are retained in memory. Persisting public IPs requires `persist_public_ip=true`; sending IP details to the RNN model requires a separate `include_public_ip_in_model_context=true`. Private, loopback, link-local, shared-CGNAT, multicast and documentation addresses are rejected.

## Directory JSON contract

Configure an HTTPS directory endpoint whose response is a JSON object:

```json
{
  "peers": [{"id":"stable-peer-id","nickname":"Peer","address":"198.51.100.10","port":43100,"room_id":"optional-room-id","expires_at":1790000000}],
  "rooms": [{"id":"room-id","name":"Public room","host_id":"stable-peer-id","host_address":"198.51.100.10","port":43110,"members":2,"max_members":16,"expires_at":1790000000}]
}
```

The module validates identifiers, address syntax, global-routability, port ranges, room capacity, payload size and record expiry. Directory responses are capped at 1 MiB; record TTL is capped at seven days. Directory servers must independently authenticate publishers, rate-limit updates and prevent impersonation. Client-side parsing is not a substitute for signed directory records or server-side authorization.

## Proxy and VPN policy

Only endpoints manually supplied by the user are represented. Proxy records contain no username/password fields; secrets remain in the platform credential store and are never exported to discovery JSON or model context. New candidates default to `enabled=false` and `trust=unverified`. A successful reachability probe is not a trust or confidentiality guarantee. No arbitrary free-proxy list is bundled or automatically used.

HTTP CONNECT and SOCKS5 support already exists in the core TCP dialer. It is not a general VPN client and does not transport UDP voice media. HTTPS requests require a TLS-capable transport adapter. Proxying signaling does not replace ICE/STUN/TURN for real-time media.

## RNN/LLM integration

`modelContext()` returns a bounded, privacy-minimized `VOICECONNECT-RNN-DISCOVERY-CONTEXT-1` object containing peer/room IDs, names, expiry and counts. It deliberately omits peer IP addresses, proxy URLs and credentials. The caller can feed this JSON into the smart model as an observation/context feature; this commit does not claim that an RNN runtime has been connected or trained on it.

`snapshot()` and `save(path)` export `VOICECONNECT-DISCOVERY-1` JSON. Public IP observations are omitted unless explicit persistence consent is enabled. The JSON includes directory records, source URLs, expiry, manually configured proxy metadata and consent/configuration flags.

## Acceptance still required

- Implement and wire a platform HTTPS fetcher with certificate verification for Windows, Linux, macOS, Android and iOS.
- Deploy an authenticated, abuse-limited directory service and define publisher signatures.
- Wire `discover()`, `save()` and `modelContext()` into the engine/UI and the actual RNN inference interface.
- Add end-to-end tests against a controlled directory, expiry/revocation tests, TLS failure tests, proxy-authentication tests and two-network peer discovery.
- Do not call this internet-wide discovery or production-ready until the above gates pass.
