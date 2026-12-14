# VoiceConnect standalone artifact and GUI evidence — 2026-12-14

## Desktop artifacts

- Windows package (MSI + ZIP): [GitHub Actions artifact](https://api.github.com/repos/amerhwitat/VoiceConnect-P2P/actions/artifacts/16731835994/zip)
- Linux package (DEB + tar.gz + screenshot): [GitHub Actions artifact](https://api.github.com/repos/amerhwitat/VoiceConnect-P2P/actions/artifacts/16661098227/zip)

The Linux artifact contains `screenshots/ci-linux.png` (1440×900). This is a CI-provided GUI capture. Its SHA-256 is `cb73ebde18b81633116a1c671ae1639a05606e9f8dfe552a437c2ea8d6590085`.

## Mobile candidates

- Android debug APK: [artifact](https://api.github.com/repos/amerhwitat/VoiceConnect-P2P/actions/artifacts/16736661549/zip)
- iOS unsigned IPA candidate: [artifact](https://api.github.com/repos/amerhwitat/VoiceConnect-P2P/actions/artifacts/16736506522/zip)
- iOS simulator ARM64 application: [artifact](https://api.github.com/repos/amerhwitat/VoiceConnect-P2P/actions/artifacts/16737001160/zip)

The iOS IPA is unsigned and requires Apple signing/provisioning. Android is a debug build. Desktop CI success is not equivalent to real two-device ICE/TURN/media acceptance.
