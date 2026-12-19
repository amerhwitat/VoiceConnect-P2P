# VoiceConnect P2P reference-image acceptance

Reference: the saved Library image `VoiceConnect P2P App Showcase.png`. It depicts a dark navy/cyan desktop client with a left identity/navigation rail, central multi-participant media workspace, right chat/emoji panel, network settings, and cross-platform feature/validation cards.

## UI mapping

| Reference area | Implementation |
|---|---|
| Home / Contacts / Rooms / Settings / About navigation | Responsive studio navigation with anchors to live app sections |
| Identity and avatar | Local GUID identity, nickname, local avatar selection and explicit profile persistence |
| Peer discovery | Room-based signaling discovery plus opt-in local directory and trusted HTTPS directory federation |
| Voice and video | Electron/WebRTC camera, microphone, screen-share and media permissions |
| Text chat + emoji | UTF-8 room chat, emoji picker and optional application-level chat encryption |
| Network connection | STUN/TURN settings, server-issued short-lived TURN credentials, selected ICE-pair diagnostics and relay-only test mode |
| Proxy | Proxy configuration is for signaling/application traffic; browser WebRTC media may still need TURN |
| VPN | Use a separately managed OS VPN such as WireGuard/OpenVPN; a web/Electron renderer cannot install a privileged VPN driver by itself |
| Direct P2P | Private offer/answer exchange for two devices; restrictive NAT/firewalls require TURN |
| Cross-platform | Electron Windows/Linux/macOS packaging workflow; native C++ OpenGL and Windows D3D11 companion builds |

## Acceptance status

- Desktop visual layout: implemented as a responsive four-column desktop workspace and stacked narrow-screen layout. This is an adaptation of the reference, not a pixel-perfect recreation of its infographic.
- GUID identity, local profile/contact persistence, room discovery, chat, file transfer and WebRTC camera/microphone: implemented in the Electron client; require physical-device acceptance.
- Trusted directory federation: implemented as an explicit HTTPS hub overlay. It is not a global Kademlia/libp2p DHT and does not federate active room signaling.
- NAT traversal: ICE/STUN/TURN code and short-lived TURN credentials are present. No production TURN/TLS endpoint has been provisioned in this repository, and forced-relay external-device acceptance is pending.
- Production call reliability: NOT ACCEPTED. No signed test record exists for two physical devices across independent NATs, carrier-grade NAT, strict firewalls, IPv4/IPv6, network handoff and long-duration calls.
- Native C++ companion: remains IPv4 UDP/audio-only; it does not yet provide camera/video, ICE/STUN/TURN, DTLS-SRTP or IPv6 parity.

## Release rule

A passing compile, localhost test, or downloadable CI artifact is not proof of Internet-call reliability. Keep the application in preview status until the external-network acceptance matrix, security review, signed packaging and operator-run production infrastructure checks pass.
