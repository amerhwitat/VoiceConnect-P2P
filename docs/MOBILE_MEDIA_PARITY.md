# VoiceConnect native mobile media parity

## Current verified boundary

The native Android and iOS frontends are native Kotlin/JNI and UIKit/Objective-C++ applications. They currently expose discovery, peer selection, messaging, authenticated room/peer directory lookup, avatars, and the existing native audio-call controls.

The mobile manifests currently request microphone and local-network permissions, but do not request camera capture permission. The iOS property list has no camera usage description. The native mobile targets therefore do not yet provide remote video calling, camera effects, screen broadcasting, or the Electron client's outgoing media filters.

The Electron/WebRTC client is a separate, feature-richer media client. Its camera, desktop/window capture, screen-audio and filter implementation must not be conflated with the native APK/IPA.

## Native implementation requirements

### Android
- Camera capture: CameraX preview and camera switching, with explicit CAMERA permission and lifecycle-safe surface management.
- Video encoding/decoding: MediaCodec hardware H.264/VP8 where supported; software fallback only after device/performance testing.
- Audio: AudioRecord/AudioTrack or Oboe/AAudio with echo cancellation, noise suppression, gain control, route changes, Bluetooth and wired headset handling.
- Screen/window broadcast: MediaProjection permission flow, foreground service, notification, user-visible stop action, rotation and app-background handling.
- Filters: GPU/RenderEffect or OpenGL ES shader graph for brightness, contrast, saturation, monochrome, sepia, temperature, blur and mirror; optional outgoing filters must operate on frames before encoding.
- Background call behavior: foreground service, audio focus, wake locks only when necessary, and thermal/battery limits.

### iOS
- Camera capture: AVFoundation AVCaptureSession with explicit NSCameraUsageDescription, front/back switching and interruption handling.
- Video encode/decode: VideoToolbox hardware H.264 and supported software fallback.
- Audio: AVAudioSession/AVAudioEngine with route changes, interruption handling, echo cancellation and audio-session category policy.
- Screen broadcast: ReplayKit Broadcast Upload Extension with user-initiated broadcast consent, extension lifecycle and stop controls. Do not attempt silent screen capture.
- Filters: Core Image/Metal pipeline for local preview and opt-in outgoing frames; audio DSP through AVAudioEngine.
- Background call behavior: CallKit integration, audio-session coordination and push-notification policy.

### Shared media transport
- Complete a native libdatachannel PeerConnection adapter, including ICE server configuration, candidate exchange, DTLS/SRTP, SDP negotiation, track lifecycle, RTP packetization, RTCP feedback, congestion control and teardown.
- Select and negotiate codecs (Opus audio, H.264/VP8 video) based on actual platform encoder/decoder support.
- Keep microphone audio, system audio and video tracks distinct; preserve synchronization and remote-stream aggregation.
- Integrate the media adapter with the existing peer identity and signaling lifecycle. Do not report the dependency build alone as a working media transport.
- Add TURN-only relay tests, NAT-restricted tests, packet loss/jitter tests and long-duration call tests.

## GUI acceptance requirements

Only expose a media control when it has a real implementation behind it. Required controls:
- Microphone mute/unmute and input route selection.
- Camera enable/disable, front/back switch, preview and resolution selection.
- Screen/window broadcast with explicit platform consent and visible stop control.
- Video filter selection, local-preview toggle and explicit outgoing-filter toggle.
- Audio effect selection and processing status.
- Call quality, bitrate, packet loss, jitter and reconnect status.
- Minimize/background behavior appropriate to the platform; desktop maximize/minimize/restore controls do not apply to ordinary mobile activities.

## Release acceptance matrix

| Target | Required validation |
| --- | --- |
| Android phone/tablet | Camera/mic permissions, front/back camera, MediaProjection, audio routes, app background, rotation, multiple device vendors |
| iPhone/iPad | AVCaptureSession, ReplayKit broadcast extension, CallKit, interruptions, audio routes, thermal behavior |
| Peer-to-peer | Two physical devices, IPv4/IPv6, symmetric NAT, STUN, TURN-only relay, packet loss/jitter |
| Media | Audio/video sync, codec negotiation, frame pacing, filter latency, CPU/GPU/battery use |
| Privacy | Explicit capture consent, stop indicators, no silent screen/audio capture, secure key storage |

## External references and licensing

- [libdatachannel](https://github.com/paullouisageneau/libdatachannel): MPL-2.0 C++ WebRTC media transport and data-channel implementation. Its build is a foundation; it still needs a native capture/codec adapter and application integration.
- [Android MediaProjection](https://developer.android.com/media/grow/media-projection): Android's user-consented screen-capture API and foreground-service requirements.
- [Apple ReplayKit](https://developer.apple.com/documentation/replaykit): iOS screen-recording/broadcast APIs and broadcast-extension lifecycle.
- [Apple VideoToolbox](https://developer.apple.com/documentation/videotoolbox): hardware-accelerated video encode/decode.
- [Android CameraX](https://developer.android.com/training/camerax): lifecycle-aware camera capture.
- [OBS Studio](https://github.com/obsproject/obs-studio): GPL-2.0 reference for capture/filter architecture only; no OBS source is copied into VoiceConnect.
- [FFmpeg filters](https://ffmpeg.org/ffmpeg-filters.html): reference for audio/video filter graph capabilities; FFmpeg is not currently linked into the native app. FFmpeg licensing depends on enabled components; preserve LGPL/GPL obligations.

## Completion rule

Do not mark native mobile video/screen share as implemented until the corresponding Android and iOS capture paths, encoded media transport, remote rendering, consent UX, and physical-device acceptance matrix all pass. A successful APK/IPA compile is only a build result, not media-feature acceptance.
