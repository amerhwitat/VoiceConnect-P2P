# VoiceConnect artwork asset guide

## Source masters
- `assets/brand/voiceconnect-mark.svg` — scalable app identity mark.
- `assets/avatars/voiceconnect-avatar-collection.svg` — six original avatar portraits; crop each cell to an individual square asset before exposing it as a selectable profile.
- `mobile/android/app/src/main/res/mipmap-anydpi-v26/ic_launcher.xml` and its foreground/background resources — Android adaptive launcher icon.

## Emoji and reactions
Messages must store Unicode code points, not raster emoji. Use the platform emoji font by default, with a searchable picker grouped into smileys, people, gestures, animals, food, travel, activities, objects, symbols and flags. Reactions should include common positive/negative/acknowledgement/emotion choices and permit custom emoji only when a safe, licensed asset is supplied. Skin-tone modifiers and ZWJ sequences must be preserved as complete grapheme clusters. Never split a multi-codepoint emoji when editing or deleting text.

## Remaining export work
- Export Android legacy density mipmaps and verify adaptive/monochrome launcher variants on API 26+.
- Create an iOS `AppIcon.appiconset` with all required PNG sizes and a valid `Contents.json`; the SVG master alone is not a valid App Store icon.
- Export individual avatar PNG/WebP assets and generate thumbnails at runtime.
- Add app splash artwork and in-app empty-state illustrations; keep text separate and localizable.
- Include asset provenance/licensing metadata and accessibility labels.

## Branding rules
Use the original VoiceConnect mark consistently. Do not copy Signal, WhatsApp, Telegram, Element, Discord or other third-party logos, emojis, sticker packs or avatar art.