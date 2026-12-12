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
