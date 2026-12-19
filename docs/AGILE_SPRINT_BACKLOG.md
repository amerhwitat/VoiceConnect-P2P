# Agile implementation backlog — VoiceConnect-P2P

**Loop:** Plan → Do → Check → Act. Keep signaling, discovery, transport, media, UI and persistence independently testable.

## Sprint 0 — implementation truth and build reproducibility (P0)
- Reconcile README, implementation status, CMake targets and actual source behavior.
- Separate LAN discovery from ICE; separate ICE gathering from successful peer connectivity.
- Build Linux, Windows and macOS packages in CI; record exact commit, toolchain, artifact hash and expiry.
- Keep unimplemented TURN/media/platform features visibly marked.

## Sprint 1 — authenticated signaling (P0)
- Authenticated rendezvous service with short-lived credentials, replay protection, rate limiting and explicit user consent.
- Exchange offers, answers, trickled ICE candidates and end-of-candidates.
- Redact tokens, TURN credentials and private candidate addresses from logs.
- No arbitrary public proxy harvesting or open-relay dependency.

## Sprint 2 — ICE/STUN/TURN (P0)
- Use a maintained WebRTC/ICE implementation for real media/data connectivity.
- IPv4 default; IPv6 opt-in and observable.
- Configurable STUN/TURN URIs; authenticated TURN credentials supplied by an operator.
- Relay-only mode and bounded retries with actionable diagnostics.
- Do not report connected until ICE state and bidirectional data/media checks pass.

## Sprint 3 — media and device lifecycle (P0)
- Microphone/camera permission, device enumeration, capture start/stop and track cleanup.
- Audio and video negotiation, reconnect and network-change recovery.
- Two physical peers across independent networks; TURN-only and UDP-blocked cases.
- No loopback-only test counts as external peer acceptance.

## Sprint 4 — persistence and shared node/model exchange (P1)
- Consent-based peer records with schema versioning, encryption for sensitive fields and expiry.
- JSON model metadata and user-controlled export/import; do not silently exchange private model weights or personal data.
- Node map shows configured/consented peers, connectivity state and explicit connect/disconnect actions.
- Do not scan arbitrary public address ranges or store third-party open proxies.

## Sprint 5 — platform packaging (P0)
- Windows EXE/MSI, Linux DEB/TGZ and macOS DMG/app bundle.
- Signed/notarized packages where platform accounts and signing credentials are available.
- Package smoke tests, install/uninstall, permissions, audio/camera and firewall checks.
- Publish only artifacts whose source SHA, checksums and platform test evidence are recorded.

**Release gate:** two-device external-network tests, authenticated signaling, direct and TURN relay paths, bidirectional media/data, IPv4 default, IPv6 opt-in, privacy checks, and verified platform packages.
