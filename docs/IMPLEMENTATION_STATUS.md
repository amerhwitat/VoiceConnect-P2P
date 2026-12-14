# VoiceConnect implementation status

## Implemented in the current source tree

| Area | State | Evidence |
| --- | --- | --- |
| Identity (UUIDv4, GUID tags), VCHM framing, discovery, lobbies, chat and contacts | implemented; core-tested | `tests/core_test.cpp` |
| Native audio capture/playback and jitter buffers | implemented; host-specific runtime acceptance remains | `src/core/audio.cpp`, core tests |
| Native ICE candidate gathering, NAT classification and retry | implemented; full ICE checks/TURN relay path not production-accepted | ICE tests and acceptance backlog |
| Native desktop GUI, Arabic/English layout and custom minimize/maximize/restore controls | implemented; screenshot CI and platform builds are separate gates | `app/ui.cpp`, `app/main.cpp`, `docs/screenshots/` |
| Electron/browser camera and microphone capture, mute, device selection, resolution/FPS requests | implemented in the separate Electron/WebRTC client; browser/device acceptance required | `clients/electron-webrtc/app.js` |
| Desktop/window sharing with explicit source picker and optional system audio | implemented in the Electron/WebRTC client; system-audio availability is browser/OS-dependent | `startScreenShare()` and media tests |
| Local video display filters and opt-in outgoing camera filter pipeline | implemented in Electron client; browser performance and remote peer acceptance pending | `rebuildOutgoingVideoTrack()`, `tests/outgoing-video-filter.test.mjs` |
| Browser capture echo cancellation, noise suppression and AGC preferences; opt-in Web Audio microphone presets | implemented in Electron client; acoustic quality is device-dependent and not certified | `rebuildOutgoingAudioTrack()`, media tests |
| Linux DEB/TGZ packaging, Windows MSI/ZIP scripts, macOS DMG configuration | build definitions present; release signing and install acceptance are separate | `packaging/`, GitHub Actions |
| Android APK and iOS unsigned IPA build definitions | present; signed production mobile builds require owner-managed signing credentials | `.github/workflows/mobile.yml` |

## Not production-accepted / still outstanding

- Native C++ call transport has not yet been migrated to the libdatachannel media stack. The pinned libdatachannel workflow is a dependency/core build foundation, not proof of native video calling.
- Full ICE connectivity checks, nomination, consent freshness, TURN Allocate/CreatePermission/ChannelBind/Refresh and relay media/data path remain acceptance gates.
- Browser/Electron mesh calling and screen share require multi-device, independent-NAT, TURN-only, long-duration, device-interruption and real-world network tests.
- Screen-share system audio depends on browser/OS capture support; the application reports when the browser does not provide an audio track.
- Outgoing Web Audio presets and canvas video filters are optional DSP paths; latency, CPU use, audio quality, frame pacing and hardware compatibility need device-level measurement.
- Group call scalability, background mobile calls, PushKit/CallKit, Android Telecom, push notifications and physical-device acceptance remain incomplete.
- Signed/notarised desktop installers, signed Android release APK, provisioned/signed iOS IPA, SBOM and final license review remain outstanding.
- Imported Electron/WebRTC subproject has no separate project license; confirm redistribution rights before publishing its binaries. Do not assume the repository's GPL-3.0 notice automatically resolves third-party source provenance.

## Release state

This repository has buildable native and Electron client surfaces and CI packaging definitions. That does not mean every platform artifact has completed its current CI run or passed production acceptance. Use workflow artifacts and the acceptance backlog as the source of truth for each release candidate.

## Historical failure fixed

`ICE gathering timed out. Check network access and retry.` was a terminal
state produced by a single short-deadline STUN query. Gathering is now
incremental, never blocks the UI, degrades to LAN/direct mode and retries with
backoff. See [ICE_NAT_TRAVERSAL.md](ICE_NAT_TRAVERSAL.md).
