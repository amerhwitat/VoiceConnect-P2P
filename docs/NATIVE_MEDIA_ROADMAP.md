# Native media, camera, screen sharing and effects

Status: **Electron/browser WebRTC supports audio/video and user-approved display sharing. Native C++ libjuice ICE is present, and an opt-in libdatachannel build foundation is added. The native C++ call path is still audio-only and is not yet using WebRTC media.**

## Selected implementation boundaries

- Native peer connection/media: libdatachannel v0.24.6 (MPL-2.0), built with its libjuice ICE backend, OpenSSL DTLS and libsrtp SRTP. This is the chosen browser-compatible C++ stack. Its optional CMake build is enabled with `-DVOICECONNECT_USE_LIBDATACHANNEL=ON`; it is OFF by default until the platform matrix is validated.
- Native ICE: the existing libjuice adapter remains the current ICE foundation. Do not create a second ICE agent in parallel.
- Browser/Electron: use the existing `RTCPeerConnection`, `getUserMedia`, `getDisplayMedia`, and track replacement flow. The Electron display capture permission handler is consent-gated and renderer isolation remains enabled.
- Signaling: retain the authenticated rendezvous WebSocket and TURN REST credential endpoint. Never accept SDP/candidate messages solely on a room name; bind every message to authenticated peer identity, approved recipient, session nonce and expiry.
- Group rooms: mesh remains suitable only for small rooms. Larger meetings require an independently deployed SFU (LiveKit, mediasoup or Janus) with room-scoped, expiring authorization; do not label mesh as SFU.

## Feature scope

### Audio capture and processing
- Select microphone and output device; remember device identifiers locally with privacy controls.
- Per-call microphone mute, output mute/deafen, push-to-talk, input/output gain and live level meters.
- Browser capture constraints: echo cancellation, noise suppression and automatic gain control.
- Optional local DSP chain: high-pass/rumble removal, RNNoise or DeepFilterNet noise suppression, VAD/noise gate, compressor/limiter, de-esser, parametric EQ and per-device presets.
- Acoustic echo cancellation requires a synchronized render/reference stream. Do not claim AEC3 from a microphone-only noise filter.
- Process locally; no audio upload for effects. Keep DSP feature flags and latency budgets, and test 10 ms frames under load.

### Video capture and camera
- Camera picker, preview, permission prompts, camera on/off, source switching, front/back selection on mobile, resolution/FPS/bitrate controls.
- Per-track lifecycle and renegotiation, simulcast/SVC where the selected stack supports it, adaptive bitrate, packet-loss concealment, keyframe requests and camera recovery after device changes.
- Optional display effects: grayscale, sepia, monochrome, blur/background replacement, brightness/contrast/saturation, crop/zoom, mirror, color temperature and low-light compensation.
- Distinguish viewer-local preview filters from sender-side encoded filters. Sender-side effects must run in the capture/encode pipeline and be tested on the receiver; CSS-only preview effects are not remote video effects.

### Desktop/window sharing
- Separate, explicit consent for monitor/window/tab capture; source picker must be OS-owned where available.
- Stop/share indicator, capture-ended recovery, display-change handling, FPS/resolution caps, optional system audio only where the OS grants it, and screen-share track replacement without tearing down audio.
- macOS Screen Recording permission and audio capture permission; Windows Graphics Capture/DXGI; Linux PipeWire portal. Never bypass OS privacy prompts.

### Call controls and GUI
- Maximize, minimize, restore and close are implemented in the native C++ custom title bar.
- Call UI should expose camera, microphone, speaker, share screen/window, stop share, device picker, audio enhancements, video effects, layout/grid, pin, fullscreen, participant list, call quality and reconnect controls.
- Controls must report capability state from the backend; never show an enabled action when the backend cannot execute it.

## Security requirements

- Require explicit peer approval before opening camera/microphone or accepting a screen share.
- Bind signaling messages to verified Ed25519 identity and an authenticated session transcript; reject replayed, expired, wrong-recipient and wrong-room messages.
- Use DTLS-SRTP for WebRTC media and DTLS for data channels. Never send raw RTP/UDP media.
- Keep identity private keys in OS secure storage (Windows DPAPI/TPM where available, macOS Keychain, Android Keystore, iOS Keychain/Secure Enclave where supported).
- Keep TURN REST shared secrets server-side; issue short-lived credentials per session. TURN relay-only acceptance must prove selected relay/relay pair, not merely ICE connected.
- Do not persist raw SDP, ICE passwords, TURN passwords, screen frames, or media payloads in diagnostics.

## Build and acceptance gates

- [ ] Build libdatachannel foundation on Linux, Windows, macOS, Android and iOS with the same pinned version and recorded dependency hashes.
- [ ] Add a native PeerConnection adapter that maps the authenticated rendezvous session to SDP offer/answer and trickle candidates.
- [ ] Verify DTLS fingerprint binding to the approved peer identity and secure-channel transcript.
- [ ] Implement audio/video tracks, sender replacement, device-change recovery and negotiated codec policy.
- [ ] Implement TURN allocation, permission, channel-bind, refresh and relay-only selected-pair assertions using an operator-controlled coturn.
- [ ] Add capture/encode DSP and video transform modules with frame ownership, bounded queues and real-time latency tests.
- [ ] Add platform screen-capture backends and OS permission handling.
- [ ] Run two physical devices on independent networks, direct ICE and forced TURN-only, packet loss, IPv4/IPv6, background/foreground and device-switch tests.
- [ ] Produce signed Android APK/AAB and iOS IPA only after signing identities are configured and tested on physical devices.

## Open-source provenance

Selected references and license boundaries:
- libdatachannel: MPL-2.0; full C++ WebRTC media transport, DTLS/SRTP and browser compatibility.
- libjuice: MPL-2.0; ICE/STUN/TURN foundation already selected in this repository.
- coturn: server-side STUN/TURN relay; deploy only on operator-owned infrastructure.
- WebRTC Audio Processing Module: AEC, noise suppression, AGC and voice activity; check exact upstream version/license and platform builds before bundling.
- RNNoise: local recurrent neural-network noise suppression; integrate only with its upstream license and attribution.
- DeepFilterNet: optional local denoising backend; review model/code licensing and model redistribution separately.
- LiveKit / mediasoup / Janus: optional SFU services for larger rooms; do not vendor or deploy without an explicit service and license decision.

This is a selected, license-aware integration plan and build foundation, not a claim that every open-source feature has been imported or that the native call path is complete.
