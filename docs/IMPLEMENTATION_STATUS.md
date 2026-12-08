# VoiceConnect implementation status

## Implemented and verified in this tree

| Area | State | Evidence |
| --- | --- | --- |
| Identity (UUIDv4, GUID tags) | complete | `tests/core_test.cpp` |
| VCHM framing, discovery, lobbies, chat, contacts | complete | core tests |
| Audio capture/playback, jitter buffer | complete (ALSA/CoreAudio/WASAPI) | core tests, runtime log |
| ICE/STUN gathering, NAT classification, retry | complete | ICE tests + live run |
| IPv4-first addressing, IPv6 fallback, dual-stack sockets | complete | policy tests |
| Native desktop GUI | complete | `docs/screenshots/showcase-en.png`, `showcase-ar.png` |
| Arabic shaping, RTL, bilingual strings | complete | `tests/text_test.cpp` |
| Linux DEB/TGZ packaging | complete | `build/*.deb`, installed-binary run |
| RPM spec, Windows MSI/ZIP scripts, macOS DMG script, CI | present, CI-produced | `packaging/`, `.github/workflows/release.yml` |

## Not implemented

- TURN allocation and ICE connectivity checks (candidates are gathered and
  published; media runs over VCHM UDP).
- Signed/notarised Windows and macOS installers.
- Video/screen-share media pipeline.
- Published release binaries.

## Historical failure fixed

`ICE gathering timed out. Check network access and retry.` was a terminal
state produced by a single short-deadline STUN query. Gathering is now
incremental, never blocks the UI, degrades to LAN/direct mode and retries with
backoff. See [ICE_NAT_TRAVERSAL.md](ICE_NAT_TRAVERSAL.md).


## Window and HTTP transport

- Minimize, maximize and restore are wired through GLFW and the custom title bar.
- HTTP GET, JSON POST and HEAD are supported over direct, HTTP CONNECT and SOCKS5 paths.
- HTTPS uses optional OpenSSL with certificate and hostname verification.
- The HTTP helper is not a public relay. End-to-end discovery/voice fallback requires a compatible authenticated signaling and TURN/TLS relay service.
- The opt-in smart profile now trains and persists a small RNN for next-event-category prediction. It is not an LLM and does not generate language.
