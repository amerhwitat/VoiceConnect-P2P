# VoiceConnect authenticated rendezvous service

This service is a **signaling rendezvous**, not a media relay. It lets authenticated
clients find peers in a named room and exchange small JSON offer/answer/candidate
messages. Voice/video packets still need a separately implemented and configured
direct transport or TURN relay.

## Deploy

1. Generate a secret: `openssl rand -hex 32`.
2. Copy `.env.example` to `.env` and set `RENDEZVOUS_TOKEN`.
3. Put the service behind an HTTPS/WSS reverse proxy (Caddy, nginx or a managed
   ingress). Do not expose the plain HTTP/WebSocket listener directly to the
   public Internet.
4. Run `docker compose up --build -d`.
5. Check `https://your-host/healthz`.

The server listens internally on port 8080. Keep the token out of source control,
logs and client-visible diagnostics. Use a secret manager for production.

## WebSocket protocol

Connect to `wss://your-host/signal` with
`Authorization: Bearer <RENDEZVOUS_TOKEN>`.

- Join: `{"type":"join","room":"room-id","peerId":"client-id","discoverable":true}` (omit or set `false` to keep the room out of the directory).
- Server response: `{"type":"joined","room":"room-id","peerId":"client-id","peers":[]}`
- Presence: `peer-joined` and `peer-left` events.
- Relay signaling: `{"type":"offer|answer|candidate|renegotiate","to":"peer-id","payload":{...}}`
- Leave: `{"type":"leave"}`

Room and peer IDs are limited to 64 ASCII letters, digits, dot, underscore and
hyphen. Rooms are memory-only and disappear when empty. Authenticated clients can list only explicitly opted-in rooms with `GET /v1/discovery/rooms`; the response includes room ID, peer count and update timestamp, never peer IPs or peer IDs. Responses are not cached. Messages are limited to
16 KiB, signal payloads to 12 KiB, rooms to 64 peers, and each connection to 60
messages per minute. A single shared bearer token is a deployment bootstrap
credential; production deployments should add per-user short-lived tokens,
revocation and abuse monitoring before public multi-tenant use.

## Security and integration status

- TLS termination is required at the reverse proxy.
- No peer IP scan, public-address website scraping, or open-proxy harvesting is performed.
- Room-directory listing is opt-in per room and authenticated; private rooms are excluded.
- Public address discovery belongs to the client ICE/STUN layer and is not treated as a stable identity.
- No SDP/media contents are persisted.
- No TURN allocation, ICE connectivity checks/nomination, DTLS-SRTP or media
  relay is implemented here.
- Existing Android, iOS, desktop and Koronos clients are **not yet wired** to
  this protocol. This server is a deployable integration target, not a claim of
  internet-wide discovery until clients are updated and an instance is deployed.
- Health endpoint exposes only aggregate room/connection counts.


## TURN REST credentials

When a coturn deployment is configured, set `TURN_SHARED_SECRET` and comma-separated `TURN_URLS` in the rendezvous service environment. The authenticated `POST /v1/turn-credentials` endpoint accepts a bounded JSON `clientId` and returns a short-lived ICE server credential object. Credentials are generated using coturn REST HMAC-SHA1 and are not cached or logged. If TURN is not configured, the endpoint returns `503 turn_unavailable`.

The shared secret must match the coturn `--static-auth-secret` value and must never be sent to clients. See `services/turn/README.md` for the deployment template. This server endpoint does not itself prove ICE checks, nomination or relay media.

## Browser origin policy

Set `RENDEZVOUS_ALLOWED_ORIGINS` to a comma-separated allowlist of exact HTTPS origins (scheme, host and optional port; no paths). The service applies this allowlist to HTTP preflight requests and browser WebSocket upgrades. Native clients without an `Origin` header continue to use bearer authentication. Wildcard CORS is not enabled. Configure the real Aurora/Octavian shell origins before enabling browser discovery or TURN credential requests.

## Room registration leases

Authenticated clients may publish or withdraw a discoverable room with `POST /v1/discovery/rooms` and JSON `{room, clientId, discoverable}`. A positive publication creates a 120-second lease; clients must explicitly renew before expiry. Setting `discoverable:false` withdraws that client from the room. The directory returns room IDs and a bounded participant count only; it does not disclose client IDs or network addresses. Publication is opt-in and is not an invitation to connect automatically.

## Browser signaling and protocol compatibility

The HTTP room-directory, TURN-credential and signaling-ticket endpoints are usable by browser clients with the configured exact-origin CORS allowlist. Browser clients first call `POST /v1/signaling-ticket` over HTTPS with the bearer token and their client ID. The service returns a single-use ticket with a short expiry (default 30 seconds). The browser then opens `wss://<host>/signal` with subprotocols `chm-vc-signal-1` and `vc-ticket.<ticket>`. The server consumes the ticket during upgrade and echoes only the base subprotocol, not the ticket.

The ticket is bound to the client ID supplied over the authenticated HTTPS request. The first WebSocket message must be a matching `hello`; the service relays bounded `offer`, `answer`, `ice`, `chat`, `smart-model` and `bye` messages to the declared target peer. Messages are not accepted from a different claimed sender ID. Browser WebSocket upgrades are origin-allowlisted. Native clients can continue using the bearer-authenticated `join/offer/answer/candidate` envelope.

This provides server-authenticated client sessions and peer-ID binding, but it is **not** cryptographic proof of a peer's long-term identity. Keep the application's separate trusted-peer approval and identity-verification policy; never auto-approve a peer merely because its client ID was accepted.

The REST room directory lists and publishes metadata leases. It does not itself create group membership or deliver media. The WebSocket relay is for direct peer signaling; media remains end-to-end WebRTC.

## Peer directory leases

Authenticated clients may publish or withdraw their peer ID with `POST /v1/discovery/peers` and JSON `{peerId, clientId, displayName, discoverable}`. The peer ID must match the authenticated client ID. Publication is opt-in and expires after 120 seconds; clients must explicitly renew. `GET /v1/discovery/peers` returns only peer ID, display name and lease timestamps. It never returns public IP addresses, local endpoints, ICE candidates or credentials. A directory listing is a discovery hint, not proof of identity or approval to connect.
