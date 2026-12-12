# VoiceConnect relay-provider discovery and account configuration

**Status:** provider catalog and secure configuration policy; no provider account is created, no secret is extracted, and no third-party TURN capacity is claimed or reserved by this commit.

## Discovery model

The application may discover *public provider documentation and service metadata* (provider name, endpoint documentation, supported transports, advertised free allowance, region, limits, terms and last-checked timestamp). It must not scan devices, browsers, password managers, environment dumps, repositories, cloud metadata endpoints, other applications or networks for unrelated accounts, passwords, API keys, tokens or relay credentials.

Credentials may be loaded only from an explicit user/admin connection flow:
- OAuth/device authorization or a provider-issued API token entered into the provider's own secure settings UI;
- operator-managed secret store or explicitly named environment variables in a server deployment;
- short-lived TURN credentials issued by the VoiceConnect rendezvous backend after authenticating the VoiceConnect user/session.

Never accept secrets from peer chat, room metadata, SDP, public discovery endpoints, arbitrary files, or other users' machines. Never commit credentials or embed long-lived TURN shared secrets in Android APK, iOS IPA, desktop binaries, source code or public config.

## Public STUN and managed TURN candidates

| Provider | Public endpoint / service | Free availability advertised | Important boundary |
|---|---|---|---|
| Google STUN | `stun.l.google.com:19302` (additional numbered hosts may be available) | Public STUN endpoint | STUN only; no relay. No SLA is implied. |
| Cloudflare Realtime | `stun.cloudflare.com:3478` | Cloudflare documents free/unlimited STUN | STUN only endpoint is public. |
| Cloudflare Realtime TURN | `turn.cloudflare.com` over UDP/TCP/TLS (documented ports include 3478, 443, 80, 5349) | Docs currently advertise a 1,000 GB shared monthly Realtime free tier, then $0.05/GB egress; TURN free when used with Realtime SFU | Requires an authorized Cloudflare account and generated credentials. Do not assume public anonymous TURN. Verify current billing/terms before enabling. |
| Metered / Open Relay | Managed TURN and Reatime signaling; free plan/trial advertised | Pricing page currently lists 500 MB TURN monthly free trial; Open Relay marketing pages also advertise a separate free relay allowance, so verify account dashboard/terms before relying on quota | Account-generated credentials required; quotas/product pages may differ. Do not publish shared credentials. |
| Self-hosted coturn | Operator-owned hostname and ports | Software is open source; compute/bandwidth are not automatically free | Deploy and secure under project/operator control; use time-limited REST credentials and TLS. |

A public STUN service reveals the client's public-facing network address to that STUN provider. Offer a privacy disclosure and user/admin opt-out. STUN does not relay media. Public STUN availability does not prove that a call will connect.

## Recommended configuration precedence

1. Authenticated VoiceConnect backend returns short-lived, per-session ICE credentials for the operator's coturn or approved managed provider.
2. Explicitly connected managed provider account can mint short-lived TURN credentials server-side.
3. Public STUN-only fallback may be used for candidate discovery (no relay guarantee).
4. Direct host candidates only when user privacy/network policy permits.

Never ship a long-term TURN username/password or coturn shared secret in a client. The server's REST shared secret remains server-side. Prefer time-limited credentials (e.g. coturn REST API) and scope expiry and quota to authenticated user/session. Rotate/revoke credentials and rate-limit issuance.

## Provider registry schema

The app should store non-secret provider metadata only:
- provider_id, display_name, documentation_url, endpoint_hostnames, supported_transports;
- service_kind (stun, turn, signaling), region, advertised_free_quota, quota_period, pricing_url, terms_url;
- credential_mode (none, oauth, api_token, backend_issued_ephemeral), last_verified_at, enabled_by_admin;
- privacy_notice, fallback_rank, health_check_status and last_health_check_at.

Credentials are held separately by the OS secret store or server secret manager and referenced by opaque credential handles. Never serialize credential values in the provider registry, export files, logs or diagnostics.

## Runtime health and fallback

- Validate configured hostnames and ports; enforce TLS certificate verification.
- Use authenticated TURN Allocate and verify relay candidate gathering with bounded timeouts.
- Run controlled ICE connectivity checks and nominated-pair validation; test consent freshness and refresh.
- Use a provider health check from a test account/owned infrastructure; never probe arbitrary public IP ranges or scan discovered hosts.
- Fail closed for TURN if credentials are missing, expired, quota exhausted or provider policy is unknown; continue with direct/STUN-only only if the user has enabled that fallback.
- Display the selected candidate pair and relay provider to users/admins, while redacting credentials.
- Keep metrics aggregate and avoid logging peer IPs unless explicit diagnostics consent is enabled.

## Integration status

This document records the provider discovery and credential model for VoiceConnect-P2P and the three OS integrations. It does not add live provider account linking, credential issuance, TURN allocation, relay packet transfer, or verified provider uptime. Those require provider credentials explicitly supplied by the operator and end-to-end network tests.
