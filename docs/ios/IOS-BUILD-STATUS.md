# iOS build status and integration contract

Updated: 2026-12-13

## What CI produces

Two separate workflows now cover iOS:

- `iOS core build (device + simulator)` cross-compiles the shared C++ core for device arm64 and simulator arm64 and uploads static-library artifacts with manifests.
- `native-mobile-builds` generates the iOS AppIcon catalogue, builds the native UIKit/Objective-C++ application for iOS device arm64, and packages an **unsigned IPA candidate**.

The repository now contains a native UIKit application target at `mobile/ios/main.mm`, an Objective-C++ bridge to the shared C++ engine, microphone permission handling, direct/group messaging UI, direct/group voice-call controls, profile-avatar selection and emoji insertion.

## What is not yet a release IPA

The unsigned IPA candidate is not a signed installable distribution package. It does not prove physical-device acceptance or App Store/TestFlight readiness. Distribution still requires the maintainer's Apple Developer signing identity, provisioning profile, entitlements, archive/export configuration and physical-device validation.

## Remaining iOS work

1. Complete AVAudioSession route/interruption recovery, CallKit and compliant incoming-call push integration.
2. Implement background-call continuity and APNs/PushKit server-side delivery.
3. Implement video calls, camera switching, screen/window sharing and TURN relay allocation.
4. Complete lobby host/join management, message reactions/receipts/threads, stickers and full emoji picker.
5. Complete Files-based backup/restore, accessibility and Arabic RTL acceptance on iPhone and iPad.
6. Test on physical iOS devices over LAN, IPv4/IPv6, NAT, relay, roaming and constrained networks.
7. Configure private signing/provisioning credentials outside the repository and publish a signed archive/IPA.

## Security and release rules

- Never commit signing certificates, private keys, provisioning profiles, TURN secrets or provider credentials.
- Do not claim end-to-end encryption until a reviewed cryptographic protocol and tests are present.
- Do not label the unsigned IPA candidate as signed, installable distribution output or App Store ready.
