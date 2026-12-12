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
- Android launcher artwork, private app data storage and foreground multicast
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
