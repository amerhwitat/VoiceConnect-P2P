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
