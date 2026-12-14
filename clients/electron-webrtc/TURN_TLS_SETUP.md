# Optional coturn TLS listener

The base production Compose file exposes TURN over UDP/TCP port 3478. Some
networks block UDP and/or nonstandard TCP ports, so production deployments
should also offer TURN over TLS/TCP where their firewall policy permits it.

This override enables a coturn TLS listener on TCP 5349. It does not share
Caddy's HTTPS port 443; Caddy already owns that listener. If your users'
firewalls permit only TCP 443, deploy TURN TLS on a separate public IP/host
or use an explicitly configured TURN/TLS provider on 443. Do not try to bind
coturn and Caddy to the same address/port.

## Provision

1. Create DNS A/AAAA records for a dedicated TURN name such as
   `turn.example.com`, pointing to the coturn public address.
2. Obtain a publicly trusted TLS certificate whose SAN contains that exact
   TURN hostname. Place its full chain at
   `turn-certs/fullchain.pem` and private key at `turn-certs/privkey.pem`.
3. Keep the private key out of Git and restrict it to the deployment account
   (for example, directory mode 0700 and key mode 0600).
4. Set `TURN_URL` in the untracked production environment file to include
   UDP, TCP and TLS transports, for example:
   `turn:turn.example.com:3478?transport=udp,turn:turn.example.com:3478?transport=tcp,turns:turn.example.com:5349?transport=tcp`.
5. Set `STUN_URL` to a comma-separated list of reachable STUN endpoints.
6. Open TCP 5349 and UDP/TCP 3478 plus the configured relay UDP range
   (49160–49200 by default) in the host firewall and upstream security group.
7. Start with both Compose files:
   `docker compose -f docker-compose.production.yml -f docker-compose.turn-tls.yml up -d --build`.

The server issues short-lived TURN REST credentials. Never place the shared
TURN secret in the browser or desktop client. The TLS override is a deployment
template; it is not evidence that a TURN server is deployed or reachable.

## Acceptance

From a genuinely external network, verify:
- TLS certificate name, chain and expiry for the TURN hostname.
- Authenticated TURN allocations over UDP, TCP and TLS/TCP.
- Forced relay-only calls select a `relay` candidate pair at both ends.
- Audio/video remain stable under packet loss, jitter and extended call duration.
- Restart, expiry and credential rotation behavior.

Record sanitized results in `PRODUCTION_DEPLOYMENT_ACCEPTANCE.md`. A healthy
HTTP health endpoint does not prove media relay or NAT traversal.
