# VoiceConnect visual identity and icon system

The shared brand source is `assets/brand/voiceconnect-app-icon.svg` (scalable 512×512 SVG). It uses a camera lens, two peer avatars, a global orbital ring, rounded-square geometry, and a cyan/blue/violet gradient. Desktop packaging renders this source through `clients/electron-webrtc/generate-icon.mjs` into a 1024px PNG and Windows ICO.

## Shared UI glyphs

`assets/brand/ui-icons.svg` is the shared SVG symbol sprite. The Electron workspace references it for Home, Contacts, Rooms, Profile, Devices, Chat, Settings and About navigation, and for direct-connection, call, microphone, camera and screen-share controls. CSS applies rounded glass-like surfaces, focus-visible outlines, responsive navigation and subtle cyan glow. SVG symbols stay vector-sharp at all display scales.

## Mobile launcher assets

- Android adaptive launcher uses `mobile/android/app/src/main/res/drawable/ic_voiceconnect_foreground.xml` with the same camera/peer/orbit visual language.
- iOS app icons are generated from the shared SVG by `mobile/ios/generate_app_icons.swift`. The script writes the AppIcon asset catalog, including the 1024px App Store icon. The iOS CMake target selects `AppIcon`; both unsigned and signed iOS workflows generate the catalog before configuring Xcode.

## Reference image slices

A companion asset archive was prepared from the three user-provided reference boards and the new generated icon atlas. It contains rounded, individually named PNG crops, high-resolution app-icon PNG/ICO variants, a contact sheet and a JSON manifest. The reference slices are visual source assets; the in-repository SVG sprite remains the canonical UI implementation so runtime controls do not depend on large raster sheets.
