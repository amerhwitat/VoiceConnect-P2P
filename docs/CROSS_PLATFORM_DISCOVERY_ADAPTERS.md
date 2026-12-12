# Cross-platform room discovery adapter

This branch adds a common version-1 room-directory contract and platform adapters.

## Endpoint contract

- `GET https://<configured-host>/v1/discovery/rooms`
- Header: `Authorization: Bearer <token>`
- Redirects are rejected; cache is disabled; TLS certificate and hostname validation must remain enabled.
- Responses are capped at 1 MiB and contain `{version:1, rooms:[{room, peerCount, updatedAt}]}`.
- Room IDs are opaque identifiers, not credentials. Private rooms are not listed unless a participant explicitly opted in at join time.

## Platform integration

- **Native C++:** `src/core/discovery.*` validates the HTTPS URL, token shape and bounded response contract. `RoomDirectoryClient` accepts an injected HTTPS transport so each platform can use its verified TLS stack. `Store::mergeRoomDirectory` validates and persists the results to `discovery-cache.json`.
- **Android:** `MainActivity` uses `HttpsURLConnection`, rejects redirects, bounds connect/read time and response size, then passes the JSON to the native C++ store through JNI. The bearer token is entered for the request and not persisted.
- **iOS:** the UIKit shell uses an ephemeral `NSURLSession`, rejects redirects, checks HTTPS and HTTP 200, bounds response size and passes parsed JSON to the native C++ store. The bearer token is not persisted.
- **Electron:** `electron/discovery-client.mjs` uses HTTPS Fetch with redirects rejected, no-store cache policy, an eight-second deadline and bounded response parsing. Cache writes use a temporary file and atomic rename with restrictive file permissions.

## Persistence and model boundary

The native and Electron cache schema stores rooms, peer hints, opt-in network observations and aggregate model features. It does not store bearer tokens. RNN features are aggregate counters and latency buckets only; raw IPs, peer IDs, room IDs, SDP, ICE passwords, credentials and message contents are excluded from model inputs.

## Acceptance boundaries not implied by this adapter

This work does **not** implement cryptographic peer identity proof, incoming-call consent UI, ICE connectivity checks/nomination, TURN Allocate/Refresh/CreatePermission/ChannelBind, relay-only media transport, or deployed rendezvous infrastructure. The existing native ICE agent currently gathers host and STUN server-reflexive candidates; its TURN configuration is informational and does not perform a TURN allocation. These are separate protocol/security and external-network acceptance tasks.

A physical two-device test, independent-network test, TURN-only test, signed iOS IPA, and production ISO boot acceptance must be recorded separately. CI compilation or parser tests cannot substitute for those tests.
