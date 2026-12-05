# Native C++ WebRTC, NAT traversal and media parity

**Status: NOT IMPLEMENTED / NOT PRODUCTION ACCEPTED.** This document prevents the native C++ desktop from being mistaken for the WebRTC-capable Electron client.

## Current native transport

The native C++ engine currently provides:
- IPv4 UDP discovery, known peers and configured bootstrap targets.
- LAN broadcast/multicast discovery when the user enables those options.
- UDP voice packet framing and a miniaudio capture/playback adapter.
- Direct endpoint resolution from known/observed peer addresses.
- Local two-engine integration tests for discovery, chat, contacts and lobby announcements.

It does **not** currently provide ICE, STUN, TURN, RFC 5389 NAT mapping checks, UDP hole-punch coordination, TURN relay fallback, DTLS-SRTP media encryption, or a production jitter-buffer/Opus media pipeline. A direct UDP call can fail behind symmetric/carrier-grade NAT, restrictive firewalls or changing network mappings. The presence of a UDP socket and a passing localhost test is not proof of Internet-call reliability.

## Current WebRTC reference implementation

The camera/microphone Electron application and signaling server are maintained in [amerhwitat/test — VoiceConnect P2P](https://github.com/amerhwitat/test/tree/feat/voiceconnect-p2p-camera/voiceconnect-p2p). That application uses browser WebRTC for audio/video/data channels, a signaling service, STUN and server-issued short-lived TURN REST credentials. Its configured trusted HTTPS directory federation is for opt-in contact discovery only; it does not federate active room signaling.

The native C++ client must not claim feature parity until it implements and passes the acceptance gates below. Do not copy the obsolete DirectPlay Voice sample or claim modern NAT traversal from DirectPlay APIs.

### Electron client's current ICE gathering recovery

The Electron/WebRTC reference client has a separate ICE gathering recovery update in
[`amerhwitat/test` commit `76f7644fd06a3f479c30b439a7eb174bcb282176`](https://github.com/amerhwitat/test/commit/6aacd40dbb2182d5b818b95ecf5717f611cbe2a1).
It uses multiple STUN endpoints, a 45-second hard gathering deadline, a 1.5-second
candidate grace period (so a usable partial SDP is returned quickly), refreshed
offer/answer text as later candidates arrive, explicit no-candidate diagnostics,
and TURN configuration validation. This is a client-side robustness improvement,
not proof of successful NAT traversal or a feature implemented in this native
C++ transport. The native C++ implementation still requires the WebRTC/ICE work
and external-network acceptance listed below.


## Required native implementation sequence

1. **Media transport foundation**
   - Integrate a maintained WebRTC implementation such as libdatachannel (or another reviewed implementation) behind a narrow MediaTransport interface.
   - Use ICE for candidate gathering/checks, STUN for server-reflexive candidates and TURN for relay fallback.
   - Support turn: UDP/TCP and turns: TLS/TCP with short-lived credentials issued by the signaling service. Never embed TURN shared secrets in the desktop binary.
   - Use DTLS-SRTP for media and DTLS/SCTP for data channels; retain explicit camera/microphone consent.
2. **Signaling and identity**
   - Add authenticated room invitations, peer GUID binding, offer/answer exchange, trickle ICE, sequence/replay protection and deterministic perfect negotiation.
   - Treat observed IP addresses as private by default. Contact directory persistence and address sharing must be separate, revocable user consents.
3. **Media quality**
   - Add Opus audio encoding/decoding, jitter buffering, packet-loss concealment, adaptive bitrate, echo cancellation, device switching and bounded queues.
   - Add H.264/VP8/AV1 video only after platform codec availability and hardware-acceleration behavior are verified.
4. **Recovery and diagnostics**
   - Expose selected ICE candidate pair (host/srflx/relay), RTT, jitter, packet loss, bitrate, reconnect attempts and media device state.
   - Restart ICE on path changes, recover signaling after network loss, and bound retry/backoff.
5. **Acceptance**
   - Two physical devices on separate networks.
   - Direct host/srflx success on permissive NAT.
   - Forced TURN-relay success with direct candidates unavailable.
   - Symmetric NAT, carrier-grade NAT, Wi-Fi/cellular handoff, restrictive TCP/TLS-only firewall, IPv4 and IPv6.
   - Long-duration audio/video, mute/unmute, device unplug/reselect, screen share, packet loss/latency injection, reconnect and crash/restart.
   - Record exact commit, OS/device/browser/codec versions, candidate pair, TURN allocation, sanitized logs and human sign-off.

## Security and release gates

- No arbitrary Internet IP scanning or unsolicited port probing.
- Only explicitly configured bootstrap/directory services are queried.
- Directory results are opt-in; a public IP is shared only after separate explicit consent.
- TURN credentials are short-lived and generated server-side.
- No production reliability claim until independent security review and the external network matrix pass.
- Windows MSI/EXE, Linux and macOS packages remain preview artifacts until signed/notarized and tested on physical hardware.
