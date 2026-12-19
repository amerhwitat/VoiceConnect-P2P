# TURN relay deployment template

This folder provisions a self-hosted coturn relay. It is a deployment template, not a live service.

## Provisioning

1. Choose a public DNS name and static public IP for the TURN host.
2. Obtain a valid TLS certificate for that DNS name and place `fullchain.pem` and `privkey.pem` under `certs/`. Protect the private key.
3. Copy `.env.example` to `.env`; generate a high-entropy `TURN_SHARED_SECRET` (at least 32 random bytes), set the realm and public IP.
4. Open UDP/TCP 3478, TCP 5349 and UDP relay ports 49160–49200 on the host firewall and cloud security group.
5. Run `docker compose up -d` on the TURN host and verify the listener and relay port range from an external network.
6. Configure the rendezvous service with the same `TURN_SHARED_SECRET` and `TURN_URLS`. The service endpoint `POST /v1/turn-credentials` returns short-lived coturn REST credentials; the shared secret stays server-side.

The rendezvous API requires its bearer token, validates the client ID, uses HMAC-SHA1 as specified by coturn's TURN REST authentication, and returns a no-store response with a bounded credential lifetime. Never expose `TURN_SHARED_SECRET` to clients or logs.

## Limits

A running coturn instance and successful credential issuance do not alone prove ICE connectivity checks, candidate-pair nomination, relay-only media, or bidirectional audio/video. Those require a compatible ICE/WebRTC client and external-network acceptance. The current portable native C++ ICE agent does not yet perform TURN Allocate/Refresh/CreatePermission/ChannelBind or ICE nomination. This template must not be described as native C++ TURN support.
