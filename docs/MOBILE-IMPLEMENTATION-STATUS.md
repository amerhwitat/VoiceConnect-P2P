# VoiceConnect mobile implementation status

Updated: 2026-12-13

This file distinguishes source-level implementation from release-grade verification. A feature is not considered complete merely because a UI control exists.

## Implemented in the integration branch

- Android and iOS native application shells reuse the shared C++ engine.
- Android: profile-avatar chooser creates a PNG and persists it to the native account store; peer avatar thumbnails are rendered from received profile data.
- iOS: profile-avatar chooser persists PNG data in the native account store; selected peer avatar is rendered.
- Android and iOS: direct messages use the shared persistent `dm:<peer-guid>` history.
- Android and iOS: group/global text sends use the existing engine broadcast path and shared `global` history.
- Android and iOS: group voice-call action starts calls to currently online peers (restricted to the joined lobby when a lobby is active).
- Android and iOS: quick emoji insertion into the message composer.
- Android: adaptive launcher icon with colour and monochrome vector layers.
- iOS: deterministic Swift/AppKit script generates the iPhone/iPad/marketing AppIcon PNG catalogue at build time.
- Android release builds no longer explicitly use the debug keystore; release signing must be configured through private CI secrets.
- Native core backup/restore exists with tests, but mobile UI integration is not yet complete.

## Verified build evidence

- Core build/test workflow on the integration branch: Linux passed for the earlier feature baseline; Windows and macOS runs are tracked in GitHub Actions.
- Android APK workflow on integration commit `97899394cb8e18535d7b478dd0453e1637ebfc7d`: Android job completed successfully for the latest group-chat/group-call implementation.
- iOS device IPA job and cross-platform core jobs are still subject to the run's final conclusions. Do not label an unsigned IPA as a signed installable distribution package.

## Not implemented / not release-verified

- Native video calls and camera capture.
- Screen/window sharing and remote-control collaboration.
- TURN allocation/relay transport and a production authenticated signaling service; current STUN gathering is not a complete ICE implementation.
- Push notifications, incoming-call wake-up, APNs/PushKit and Android Telecom/foreground-call service integration.
- Background-call continuity when the app is suspended or destroyed.
- End-to-end encryption, verified device linking, forward secrecy and independent cryptographic review.
- Message edit/delete, threaded replies, reactions stored as protocol events, read receipts, typing indicators, polls, stickers/GIF catalogue and full emoji picker.
- Full lobby discovery/host/join management UI on mobile; group calls currently target online peers in the current lobby, or online peers when no lobby is selected.
- Mobile backup/restore file-picker workflows.
- Complete screen-reader/accessibility, Arabic RTL and small-screen acceptance across all native mobile screens.
- Signed Android release APK/AAB, signed iOS archive/IPA, provisioning profiles, TestFlight/App Store acceptance and physical-device network/audio matrix.

## Release requirements

1. Run Android build, APK metadata/ABI verification and install/smoke test on physical devices.
2. Run iOS device and simulator builds; package unsigned IPA only as a CI candidate.
3. Configure maintainer-controlled Android signing and Apple signing/provisioning secrets outside the repository.
4. Add the missing relay/signaling, video/screen-share and push/background infrastructure before claiming those features.
5. Publish checksums, SBOM, source revision and build provenance for every release artifact.


## Signing and release pipeline

The `.github/workflows/mobile-release.yml` workflow builds production Android and iOS packages only when the maintainer-provided signing secrets are present. It never stores signing material in Git.

Android Actions secrets:
- `ANDROID_KEYSTORE_BASE64`: base64-encoded private JKS/PKCS12 release keystore.
- `ANDROID_STORE_PASSWORD`
- `ANDROID_KEY_ALIAS`
- `ANDROID_KEY_PASSWORD`

Apple Actions secrets:
- `IOS_DISTRIBUTION_CERTIFICATE_BASE64`: base64-encoded Apple Distribution .p12.
- `IOS_DISTRIBUTION_CERTIFICATE_PASSWORD`
- `IOS_APP_STORE_PROFILE_BASE64`: base64-encoded App Store Connect provisioning profile for `app.voiceconnect.p2p`.
- `IOS_TEAM_ID`
- `IOS_CI_KEYCHAIN_PASSWORD`: ephemeral CI keychain password.

The release workflow verifies Android APK signatures, AAB signatures, package metadata and native ABI payloads. It archives and exports the iOS app, then verifies the IPA contains an app executable and provisioning profile and passes `codesign --verify`. Missing signing secrets produce a visible notice and skip the signed-release steps; no unsigned output is mislabeled as production.

The CI runner cannot perform physical-device acceptance tests. Before store publication, test the signed Android APK/AAB on supported Android devices and install the IPA through TestFlight/App Store Connect, then exercise microphone permission, audio routing, discovery, direct/group messaging, incoming/outgoing calls, background/foreground transitions, accessibility and Arabic RTL. Keep the signing secrets under maintainer control and rotate them if exposed.
