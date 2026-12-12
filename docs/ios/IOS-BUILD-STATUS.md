# iOS build status and integration contract

## What CI produces

The `iOS core build (device + simulator)` workflow cross-compiles the existing
C++ `voiceconnect_core` static library for:

- iOS device: arm64 / `iphoneos`
- iOS simulator: arm64 / `iphonesimulator`

Each artifact includes `libvoiceconnect_core.a` and a build manifest with the
Xcode/SDK versions, target, deployment target, architecture, and SHA-256.

## What this is not

These artifacts are **not an iOS application and are not an IPA**. The current
repository's GUI is a GLFW/OpenGL desktop application. It does not yet contain
a UIKit/SwiftUI application target, iOS lifecycle/audio-session integration,
permission prompts, app entitlements, an iOS-specific transport/UI adapter, or
an Xcode archive/export configuration. A static library cannot be installed
or launched as an iPhone app.

The next implementation work for a genuine iOS release is:

1. Add a SwiftUI application target and Objective-C++ bridge to the core.
2. Replace the desktop GLFW/OpenGL frontend with a native iOS UI and rendering
   path; do not attempt to use the desktop windowing backend on iOS.
3. Integrate AVAudioSession/AVAudioEngine, microphone permission handling,
   interruption/route changes, and background-audio policy.
4. Connect authenticated rendezvous, peer approval, and ICE/TURN to the app
   lifecycle; store provider credentials in Keychain, never in source or JSON
   fixtures.
5. Add simulator tests and physical-device tests on at least two signed devices.
6. Configure signing, provisioning, archive, and App Store/TestFlight export
   using the maintainer's Apple Developer credentials.

## Release gate

Do not label the static-library artifacts as an IPA, do not claim device
acceptance from simulator builds, and do not commit signing certificates,
private keys, provisioning profiles, TURN secrets, or provider account
passwords to the repository.
