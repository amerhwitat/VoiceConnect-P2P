# Peer, room and network discovery

## Discovery sources

1. **LAN:** retain the existing bounded IPv4-first UDP discovery and known-peer resolver.
2. **Internet rooms:** use the authenticated rendezvous endpoint `GET /v1/discovery/rooms` over HTTPS. The bearer credential is sent only in the Authorization header. The directory returns room IDs, current peer counts and update timestamps; it never returns peer IP addresses or peer identifiers.
3. **Peer introduction:** join a room over WSS and receive its peer IDs; exchange bounded offer/answer/ICE-candidate JSON through the authenticated signaling channel. A peer must explicitly approve a connection before media or data transfer.
4. **Public address:** use configured STUN servers and the ICE server-reflexive candidate. Do not scrape arbitrary "what is my IP" websites. The public address is a transient connectivity observation, not a stable identity. Persist it only after a separate user opt-in and give it a short expiry.
5. **Relays and proxies:** use only operator-configured, authenticated TURN services and user-configured HTTP CONNECT/SOCKS proxies. Do not crawl, harvest, test, or automatically route through unauthenticated open proxies or free VPN endpoints. They can observe or alter traffic, are frequently compromised, and are not a reliable media relay. HTTP(S) is for HTTPS/WSS signaling and diagnostics; arbitrary UDP voice media is not automatically tunnelled by HTTP.

## Peer directory contract

- `GET /v1/discovery/peers` lists only clients that explicitly published a 120-second lease.
- `POST /v1/discovery/peers` publishes or withdraws the caller's peer ID; `peerId` must equal `clientId`.
- Responses contain peer ID, display name and lease timestamps only. No public IP, local endpoint, ICE candidate, credentials or chat content is returned.
- A discovered peer remains Pending. A peer ID is not cryptographic identity proof or consent to connect.

## Room directory contract

`GET /v1/discovery/rooms` requires the same bearer authentication as the signaling service. A room appears only when at least one joining peer sets `discoverable: true` in its join message. A room created without that opt-in remains private. Responses are `Cache-Control: no-store` and contain only:

- `room`: opaque room ID
- `peerCount`: number of currently connected peers
- `updatedAt`: server timestamp in milliseconds

The directory is ephemeral and in-memory. It does not provide offline user search or a permanent global room catalogue.

## Local JSON persistence

The companion schema is `discovery-cache.schema.json`. Store the cache separately from account credentials and chat history. Use atomic temp-file + fsync + rename writes, cap the cache size, validate on load, and expire stale records before reconnect attempts.

- Peer records are hints only. A cached address is not proof of identity; verify the peer cryptographically and require approval.
- Room records contain public room metadata only; do not persist room membership lists without consent.
- Network observations are stored only after opt-in and expire quickly. Default IPv4; IPv6 remains opt-in.
- Never write bearer tokens, TURN passwords, proxy credentials, private keys, SDP, ICE passwords, chat text, or raw peer identity/address data into model training inputs.
- `modelFeatures` contains aggregate connection-success and latency buckets only. It is suitable as bounded RNN feature input; it is not an LLM and must not autonomously choose untrusted endpoints or initiate calls.

## Signaling and TURN boundary

- `POST /v1/signaling-ticket` returns a one-use ticket bound to a client ID; the Aurora browser WebSocket relay accepts it only for the matching `hello.from` value.
- This is server-session binding, not long-term cryptographic identity proof. Keep explicit trusted-peer approval.
- `POST /v1/turn-credentials` issues short-lived coturn REST credentials only when a server-side shared secret and TURN URLs are configured.
- The repository includes a coturn deployment template, not a deployed relay.

## Implementation boundary

This change adds authenticated room-directory enumeration to the rendezvous service and tests its privacy gate. It does **not** integrate the directory client into the native C++/Electron/Android/iOS clients, deploy a public rendezvous service, implement native TURN allocation/ICE nomination, or prove cross-network media. Those remain separate acceptance gates.
