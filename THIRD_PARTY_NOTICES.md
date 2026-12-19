# Third-party notices

## libjuice

- Project: https://github.com/paullouisageneau/libjuice
- Version pinned by CMake: v1.7.6
- License: Mozilla Public License 2.0 (MPL-2.0)
- Integration: linked as a static dependency through CMake FetchContent; no upstream source files are copied or modified in this repository.
- Source and license: https://github.com/paullouisageneau/libjuice/tree/v1.7.6
- Exact MPL-2.0 text is also retained at `third_party/licenses/libjuice/LICENSE` and in Android/iOS app resources.
- Local adapter: `src/core/ice_transport.h` and `src/core/ice_transport.cpp` are VoiceConnect code and are not libjuice source files.

When distributing builds that include libjuice, preserve the MPL-2.0 notices and make the exact corresponding source version available to recipients as required by the license. Review the upstream license and source archive for each release. Do not represent this notice as legal advice.

## coturn

- Project: https://github.com/coturn/coturn
- Role: separate operator-managed STUN/TURN service; it is not linked into the VoiceConnect application binary.
- The repository contains deployment configuration only. The operator is responsible for choosing a coturn release, retaining its license notices, securing the host and supplying credentials.

## libdatachannel

- Project: https://github.com/paullouisageneau/libdatachannel
- Version pinned by the optional native media foundation: v0.24.6.
- License: Mozilla Public License 2.0 (MPL-2.0).
- Integration: optional CMake FetchContent dependency, compiled by `.github/workflows/native-webrtc-media.yml`. The current branch builds the dependency and links the shared native core; it does not yet route native calls through libdatachannel.
- Upstream license and source: https://github.com/paullouisageneau/libdatachannel/tree/v0.24.6
- Retain the exact upstream license and source corresponding to each distributed build.

## FFmpeg / libavfilter (research reference only)

- Project: https://ffmpeg.org/
- Documentation: https://ffmpeg.org/ffmpeg-filters.html
- Role: researched option for future native audio/video filter graphs; not linked, vendored or used by the current application.
- FFmpeg is mainly LGPL-licensed, with optional GPL components and filters. A future integration must explicitly document enabled components and preserve their license obligations. Do not enable GPL-only filters in a build advertised as LGPL-only.

## OBS Studio (feature reference only)

- Project: https://github.com/obsproject/obs-studio
- License: GPL-2.0.
- Role: reference for capture-source, filter and media-pipeline feature design only. No OBS source code or binaries are integrated into VoiceConnect.
