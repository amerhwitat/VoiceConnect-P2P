> Historical release-gate snapshot imported from the previous implementation repository. Do not treat its statuses or artifact links as current. Use current VoiceConnect-P2P Actions runs and `docs/STANDALONE_ARTIFACT_AND_GUI_EVIDENCE_2026-12-14.md` for present evidence.\n\n# Latest CI evidence — 2026-12-07

Candidate source commit: `af2047ee3ba9163874893bf24a2b62ec1f5c2c08`.

- [Cross-platform Electron validation #47668471506](https://github.com/amerhwitat/test/actions/runs/47668471506): PASS on Windows, Linux and macOS. Windows base, Direct3D 11 and OpenGL package checks, MSI install/uninstall smoke tests, packaged GUI startup and input smoke checks completed successfully; Linux and macOS package jobs completed successfully.
- [Python/Web/Aurora tests #47668470651](https://github.com/amerhwitat/test/actions/runs/47668470651): PASS — Node/Web, native Aurora smoke test, Python 3.8 and Python 3.14.
- [Security analysis #47668470633](https://github.com/amerhwitat/test/actions/runs/47668470633): PASS — CodeQL, dependency audit, secret scan and SBOM generation.
- Preview artifacts from cross-platform run #47668471506: [Linux desktop](https://github.com/amerhwitat/test/actions/runs/47668471506/artifacts/15995024660), [macOS desktop](https://github.com/amerhwitat/test/actions/runs/47668471506/artifacts/15995404544), [Windows base desktop](https://github.com/amerhwitat/test/actions/runs/47668471506/artifacts/15995643013), [Windows Direct3D 11](https://github.com/amerhwitat/test/actions/runs/47668471506/artifacts/15995732831), [Windows OpenGL](https://github.com/amerhwitat/test/actions/runs/47668471506/artifacts/15995862428), [native chat clients](https://github.com/amerhwitat/test/actions/runs/47668471506/artifacts/15994968608), [browser extensions](https://github.com/amerhwitat/test/actions/runs/47668471506/artifacts/15995930389).
- These are unsigned, temporary CI preview artifacts. The successful CI jobs do not establish installation acceptance on independently administered physical computers, successful calls across independent networks, TURN-only operation, production deployment, signing/notarization, or an independent security review.

Release decision remains **BLOCKED — preview only; not production-certified**. Keep PR #8 draft and unmerged until two-physical-device network acceptance, independent security review, signing/notarization and live production signaling/TURN acceptance are complete.

---

## Latest candidate evidence — source commit de8e1ec25cf936d71baf060b3e3e3502b3aaff60 (2026-12-04)

This source candidate adds rate-limited opt-in peer-directory search, consent-aware IP retention/revocation, and safe avatar rendering in search results.

- [Cross-platform validation #47428009680](https://github.com/amerhwitat/test/actions/runs/47428009680): Linux build/package PASS; Windows packaging and GUI-click checks IN PROGRESS; macOS build/package QUEUED at this status update.
- [Security analysis #47428009723](https://github.com/amerhwitat/test/actions/runs/47428009723): PASS — CodeQL, dependency audit, secret scan and SBOM.
- [Python/Web/Aurora #47428009704](https://github.com/amerhwitat/test/actions/runs/47428009704): PASS — Python 3.8/3.14, Node/Web, and native Aurora Wayland smoke test.
- Native Java/Python/C++ companion clients and production Compose/container/Caddy configuration checks: PASS in cross-platform run #47428009680. This is not a production deployment.
- The committed npm lockfile reports zero high and zero critical advisories. Moderate Electron Builder toolchain advisories remain for release review.

Available preview downloads from run #47428009680 (temporary CI artifacts; repository access may be required):

- [Linux desktop package](https://github.com/amerhwitat/test/actions/runs/47428009680/artifacts/15891433407) — 352 MB.
- Windows package: pending the Windows base/D3D11/OpenGL build, installer/uninstaller, startup and mouse-click checks.
- macOS package: pending the macOS runner.

The separate native C++ desktop repository [PR #1](https://github.com/amerhwitat/VoiceConnect-P2P/pull/1) passed Windows, Linux and macOS build/test/package CI in [run 47427318416](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47427318416). Windows includes OpenGL and Direct3D 11 executables plus WiX MSI, NSIS EXE installer and ZIP; Linux includes DEB/TGZ; macOS includes DMG/TGZ. Its artifacts expire 2027-01-03:

- [Native Windows package bundle](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47427318416/artifacts/15892103193).
- [Native Linux package bundle](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47427318416/artifacts/15889639930).
- [Native macOS package bundle](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47427318416/artifacts/15891866484).

The Electron artifacts are unsigned CI previews retained for 90 days, not permanent signed releases. The native C++ artifacts are also unsigned previews. No Authenticode signing, Apple notarization, production deployment, physical two-device acceptance or independent security review is claimed.

# VoiceConnect release-gate status

Last updated: 2026-12-04
Release status: **BLOCKED — preview only; not production-certified**

This file records verified evidence, not intended behavior. Source changes, queued jobs, simulated tests, container builds, and generated packages do not count as physical-device or production acceptance.

## Historical candidate evidence — superseded by the latest candidate above

Candidate commit: `90371ef0a48cfd00d5232147c0c4d6488be9d95b`.
Cross-platform workflow run: [#41181548364](https://github.com/amerhwitat/test/actions/runs/41181548364).

- Linux desktop package build and artifact upload: PASS.
- macOS desktop package build and artifact upload: PASS. This is an unsigned CI preview package, not a signed/notarized release.
- Browser extension validation/package: PASS.
- Native companion chat client builds: PASS.
- Production infrastructure Compose/container/Caddy validation: PASS; no production deployment occurred.
- Windows npm tests: PASS. Windows base package build is still running; MSI install/uninstall, packaged GUI startup and Windows artifact upload have not yet run.
- CodeQL on this candidate: FAIL — reports 3 high-severity and 2 medium-severity alerts in PR #8. Treat all as release blockers until each alert is inspected, fixed or formally dispositioned with evidence, and a clean scan passes. The available check summary does not include sufficient alert detail to safely prescribe source edits.
- The workflow's dependency audit steps passed on the Linux/macOS jobs. This does not clear CodeQL findings or constitute an independent review.

Preview artifact pages (GitHub login and repository access may be required):
- [Linux desktop](https://github.com/amerhwitat/test/actions/runs/41181548364/artifacts/13035541279)
- [macOS desktop](https://github.com/amerhwitat/test/actions/runs/41181548364/artifacts/13035172130)
- [Browser extensions](https://github.com/amerhwitat/test/actions/runs/41181548364/artifacts/13035546093)
- [Native chat clients](https://github.com/amerhwitat/test/actions/runs/41181548364/artifacts/13035581040)

These are preview downloads from a pull-request run, not public production release assets. Artifact retention and repository access controls apply.

## Automated source and CI controls

- `voiceconnect-p2p/package-lock.json` is committed. The lockfile workflow generated it and a clean `npm ci --ignore-scripts` verification passed in run #41120372384.
- Desktop CI uses the committed lockfile when present and Node 24.22.1. Dependency audit reports must be valid, complete JSON; missing/incomplete/error reports fail closed. High and critical findings block builds.
- Electron is pinned to 45.2.0. A clean three-platform audit for the current final commit is still required; older Electron 41.x audit results do not prove the 45.2.0 dependency graph is clean.
- Windows CI builds base, Direct3D 11 and OpenGL variants, verifies MSI installation/uninstallation, and launch-tests packaged apps. These steps passed on source candidate `2d551f2440c41ecac8cc455429ecf991a37aa63e` in cross-platform run #41182742327; the documentation-only status update is commit `d1087673f608c2f7994e9e0a69d0e8c0ed533b46`.
- Infrastructure CI validates Compose interpolation, builds the production signaling container and validates Caddy configuration. This does not prove DNS, TLS, external firewall, TURN allocation or real media relay.
- `voiceconnect-security.yml` adds CodeQL JavaScript/TypeScript analysis, a lockfile-based `npm audit --audit-level=high` gate, Gitleaks history scanning and CycloneDX SBOM generation. GitHub Dependency Review was removed after its action reported that this repository's dependency graph is disabled. The replacement audit does not depend on that setting. The workflow must pass on the final commit; no independent security review is implied.
- `voiceconnect-release.yml` requires clean npm audit, npm tests, Windows Authenticode signatures, macOS code-signature verification, Gatekeeper assessment and notarization stapling. A release tag must point to a commit reachable from `main`.
- Preview publication in `voiceconnect-build.yml` remains explicitly labeled unsigned and prerelease. It requires the tagged commit to be reachable from `main` and complete platform audit artifacts.

## Two-physical-device acceptance — NOT RUN

Use `DEVICE_ACCEPTANCE_EVIDENCE_TEMPLATE.md` and `FILE_TRANSFER_TEST_PLAN.md` on two separate physical devices and distinct user profiles. Test camera/microphone consent and denial, device switching, direct and room calls, screen sharing, different NATs, authenticated TURN UDP/TCP relay, 25 MiB transfers, hashes, Save As, overwrite/cancel, interruptions, reconnect, expiry and memory caps. Record OS/browser/app versions, commit SHA, UTC timestamps, sanitized logs and hashes. A CI browser process or same-host test is not a substitute.

No physical-device results are claimed. Actual hardware, two separate networks and human operation are required.

## Signing and notarization — OWNER CREDENTIALS REQUIRED

Configure protected Actions secrets for Windows (`WINDOWS_CSC_LINK`, `WINDOWS_CSC_KEY_PASSWORD`) and Apple (`MACOS_CSC_LINK` or `APPLE_CSC_LINK`, corresponding key password, `APPLE_ID`, `APPLE_APP_SPECIFIC_PASSWORD`, `APPLE_TEAM_ID`) or a supported managed signing service. Never commit certificates or private keys. The signed release workflow verifies the signatures and notarization; it will fail closed when required credentials are absent or invalid.

No signing secrets were inspected or assumed to exist. No signed package, notarized application or trusted publisher identity is claimed.

## Live deployment — NOT DEPLOYED

`voiceconnect-deploy-production.yml` is a manual, protected-environment workflow. It checks deployment secrets, deploys only the `main` branch, and verifies HTTPS health, TURN credential configuration, admin invitation issuance and a WSS welcome handshake. It must not be dispatched until the code is merged, the `production` GitHub Environment has required reviewers, and the owner has configured all deployment secrets and variables.

See `PRODUCTION_DEPLOYMENT_ACCEPTANCE.md` for DNS, SSH, firewall, Caddy/TLS, coturn, monitoring, backup, external TURN allocation and rollback requirements. The HTTP health/ICE configuration checks do not establish actual TURN allocation or successful ICE relay. No production server, DNS, certificate, or external TURN test is claimed.

## Independent security and cryptographic review — NOT STARTED

`SECURITY_REVIEW_SCOPE.md` defines the independent review brief and required reviewer attestation. The review must cover signaling authorization, invitations, TURN credentials, WebSocket abuse controls, Electron IPC, browser extensions, file-transfer state/resource controls, container/deployment boundaries, dependency provenance and the experimental chat encryption design. The reviewer must be independent and report against an exact commit SHA. CodeQL, Gitleaks, dependency review, npm audit and SBOM generation are useful automated controls, not a penetration test or cryptographic audit.

No independent review, penetration test or cryptographic certification is claimed.

## P2P reliability implementation update — 2026-12-05

The current feature branch now includes:
- Actual WebSocket `directory-search` server handling (the UI message previously had no matching server handler), bounded search, and explicit consent/revocation integration tests.
- Optional authenticated federation across explicitly configured HTTPS directory hubs. The server-to-server token is never sent to browser clients. This is a trusted directory overlay, not a DHT; it does not federate live room signaling.
- WebSocket ping/pong liveness, slow-consumer backpressure closure, signaling payload validation and delivery acknowledgement.
- Client signaling reconnect with bounded exponential backoff, deterministic WebRTC perfect negotiation, bounded ICE restart attempts, and selected candidate-pair type diagnostics.
- Server-issued 1-hour TURN REST credentials, TURN URL validation, retention of those server credentials when applying manual network settings, and a relay-only diagnostic ICE policy.
- Added unit/integration/static contract tests for directory search, federation privacy, TURN credentials and ICE/reconnect behavior.

These changes are committed to PR #8 but remain subject to exact-head CI. No live federation hubs, coturn host, DNS, certificates, or two-device external-network test environment have been provisioned by this repository change.

## Explicit functional limitations

- A single-server opt-in peer directory can search saved profiles by nickname/GUID while the user is in an invited room. IPs are returned only when the peer separately enabled address sharing; revoking save consent removes the directory record. There is no federated Kademlia/libp2p DHT, cross-server search or public room directory.
- TURN TLS on port 443 is not part of the current deployment template; the template uses TURN UDP/TCP on 3478 plus a configured UDP relay range.
- Java/Python/C++ companion clients are chat clients, not native WebRTC media clients.
- File transfers do not support resume after disconnect, offline inbox, folder transfer or malware scanning.
- Experimental encrypted chat is not independently audited and must not be marketed as certified end-to-end encryption.

## Publication decision

Keep PR #8 draft and unmerged until latest-commit automated workflows pass, all dependency advisories are reviewed, physical-device evidence is complete, an independent security reviewer signs off, and deployment and signing decisions are evidenced. Production release additionally requires signed/notarized packages and successful live HTTPS/WSS/TURN validation.

Do not create a production tag, merge, or publish on the basis of queued checks or source changes alone.
