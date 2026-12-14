# VoiceConnect native mobile applications

This directory contains native Android (Kotlin/JNI) and iOS (UIKit/Objective-C++)
frontends linked directly to the shared C++17 core. They are native applications,
not WebViews and not the desktop GLFW UI.

## Included mobile GUI

- Peer list with online/offline state and peer selection.
- LAN discovery and call/end-call controls.
- Direct chat with the selected peer.
- HTTPS room-directory and Internet-peer lookup panels.
- Bounded JSON ingestion into the persistent discovery cache.
- Internet-discovered peers are explicitly shown as **Pending approval**;
  directory discovery does not authenticate or approve an identity.
- Dark high-contrast interface carried forward from the earlier mobile UI.
- Rounded neon VoiceConnect camera/network launcher artwork shared with the desktop brand; iOS AppIcon asset catalog is generated at build time from the same scalable SVG source.
- Private app data storage and foreground multicast
  lock management while the app is active.

The directory clients require an HTTPS endpoint and a bearer token entered at
request time. Tokens are not persisted. Redirects are rejected and response
bodies are capped at 1 MiB. TLS certificate and hostname validation use the
platform HTTPS stacks.

## Android debug APK

Requirements: JDK 17, Android SDK platform 35, NDK 27.2.12479018,
CMake 3.30.5 and Gradle 8.9.

```sh
gradle -p mobile/android --no-daemon :app:assembleDebug
```

Output:
`mobile/android/app/build/outputs/apk/debug/app-debug.apk`

The debug variant is locally debug-signed and uses the application ID suffix
`.debug`. Release builds are not signed with the debug key. Configure the
following protected CI environment values to sign a release variant:
`ANDROID_KEYSTORE_PATH`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`,
and `ANDROID_KEY_PASSWORD`.

The APK workflow verifies the launcher package and the native libraries for
`arm64-v8a`, `armeabi-v7a`, and `x86_64`.

## Signed release workflow

The repository includes
[`.github/workflows/mobile-release.yml`](../.github/workflows/mobile-release.yml).
It runs on a version tag or manual dispatch. It checks whether signing secrets
are present without printing their values. Signed jobs remain skipped when
credentials are missing; the regular mobile workflow continues to produce a
debug APK and unsigned iOS IPA candidate.

Configure these repository Actions secrets to enable signed release jobs:

- Android: `ANDROID_KEYSTORE_BASE64`, `ANDROID_STORE_PASSWORD`,
  `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASSWORD`.
- iOS: `IOS_DISTRIBUTION_CERTIFICATE_BASE64`,
  `IOS_DISTRIBUTION_CERTIFICATE_PASSWORD`, `IOS_APP_STORE_PROFILE_BASE64`,
  `IOS_TEAM_ID`, and `IOS_CI_KEYCHAIN_PASSWORD`.

The signing identities must belong to the release owner and match the app's
bundle/application identifiers and distribution profile. Do not commit these
files or values to the repository. The workflow cannot create or recover
private signing credentials.

## iOS device build / unsigned IPA candidate

Requirements: macOS, Xcode, CMake and an iOS SDK.

```sh
cmake -S . -B build-ios -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DVOICECONNECT_BUILD_APP=OFF -DVOICECONNECT_BUILD_TESTS=OFF \
  -DVOICECONNECT_BUILD_IOS_APP=ON
cmake --build build-ios --config Release --target voiceconnect_ios
```

CI packages the built app as `VoiceConnect-P2P-iOS-unsigned.ipa`. It is an
unsigned build candidate, not an installable production IPA. Device
installation and distribution require Apple signing certificates and a
matching provisioning profile. No signing credentials are stored in this
repository.

## Data and security boundaries

- App data uses the platform-private application container.
- Android asks for microphone and (on supported Android versions) nearby-Wi-Fi
  permission. Denying microphone permission leaves network/chat UI available.
- iOS declares microphone and local-network usage descriptions.
- Directory responses populate a durable cache; discovered identities remain
  pending and are not trusted solely because they appear in a directory.
- The current core still does not provide production ICE connectivity checks,
  TURN relay allocation/traffic, or cryptographic identity verification.
- Background calling, push notifications, CallKit/Android Telecom, Bluetooth
  route management and audio interruption recovery require additional native
  lifecycle work and physical-device acceptance.

## Previous build artifacts

See [artifacts/previous-builds.md](artifacts/previous-builds.md) for the
previously verified APK and unsigned IPA candidate provenance, run IDs,
artifact IDs and SHA-256 values.


## Cryptography and network integration status

The shared C++ core now contains a Monocypher-based Ed25519 identity and
recipient-bound ephemeral X25519 handshake API, SHA-512 HKDF directional
session keys and XChaCha20-Poly1305 authenticated encryption. It also contains
a candidate-pair checklist state machine. These compile into the native
Android/iOS shared library and are covered by core CI tests.

The mobile frontends do not yet persist private identity keys using Android
Keystore or iOS Keychain, and the existing chat/voice engine packet paths do
not yet call the encryption API. The checklist is not a live STUN check
transport. Therefore the current mobile app is not yet a production E2EE/ICE
calling client. See
[Cryptographic identity and sessions](../docs/CRYPTOGRAPHIC_IDENTITY_AND_SESSIONS.md)
and [ICE/NAT traversal](../docs/ICE_NAT_TRAVERSAL.md).

The TURN REST credential endpoint and coturn deployment template are present
under `services/rendezvous` and `services/turn`; no relay host is deployed by
the build workflow. Production TURN tests require an operator-owned server,
TLS certificate, DNS, firewall rules and protected shared secret.


## Media feature parity status (important)

The native Android/iOS applications currently provide the native peer list, discovery, messaging, and the existing native audio-call control path. They do **not** yet expose camera capture, remote video tracks, desktop/window broadcasting, or the Electron client's video/audio filter presets. The Electron/WebRTC client is the current implementation of camera/video, desktop sharing, and media effects. Do not describe the current APK or unsigned IPA as having full media-feature parity.

The next native-mobile media milestone is tracked in [MOBILE_MEDIA_PARITY.md](../docs/MOBILE_MEDIA_PARITY.md). It requires platform capture/encoding, WebRTC media-track transport, OS-specific screen broadcasting, audio/video effect pipelines, lifecycle handling, and physical-device acceptance before those controls should be exposed in the native mobile GUI.
