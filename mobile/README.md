# VoiceConnect native mobile builds

The mobile clients call the existing C++17 `voiceconnect_core` directly. They
are native app shells, not a WebView and not the desktop GLFW window.

## Android APK

Requirements: JDK 17, Android SDK platform 35, NDK 27.2.12479018, CMake 3.30.5,
and Gradle 8.9.

```sh
gradle -p mobile/android assembleDebug
```

APK output:
`mobile/android/app/build/outputs/apk/debug/app-debug.apk`

The debug APK is signed with the local Android debug key. For Play Store
distribution, configure a private release keystore and a production signing
workflow. The app asks for microphone permission and uses the app-private
files directory for the existing C++ peer/contact/chat store.

## iOS app / IPA

Requirements: macOS, Xcode, CMake, and an iOS SDK.

```sh
cmake -S . -B build-ios -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DVOICECONNECT_BUILD_APP=OFF -DVOICECONNECT_BUILD_TESTS=OFF \
  -DVOICECONNECT_BUILD_IOS_APP=ON
cmake --build build-ios --config Release --target voiceconnect_ios
```

An unsigned device build can be packaged as an IPA-shaped ZIP for inspection
and CI artifact handoff. It cannot be installed on a physical iPhone until
signed with an Apple Distribution/Development certificate and a matching
provisioning profile. CI does not invent or embed signing credentials.

## Current mobile feature scope

- Native peer list, discovery trigger, call/end-call controls, and direct chat.
- Existing C++ UDP discovery, voice/audio engine, contacts and local store are
  reused rather than reimplemented in a second protocol stack.
- App data is stored in each platform's private application container.
- Background execution, push notifications, CallKit/Android Telecom integration,
  Bluetooth route selection, audio interruption recovery, and mobile-specific
  NAT/relay signaling still need dedicated acceptance work.
- iOS local-network and microphone permission prompts are declared. Android
  microphone permission is requested at runtime.

The app does not bypass network policy, OEM controls, or platform permission
prompts. The existing UDP engine still requires a network path that permits
its traffic; a hosted authenticated signaling/TURN relay is a separate
deployment requirement.
