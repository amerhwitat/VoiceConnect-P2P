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

## Release signing status and required repository secrets

The signed-mobile workflow currently has no usable signing credentials in the repository Actions environment. Run [signed-mobile-releases #49343235476](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/49343235476) completed its preflight checks but skipped every signing/build/export/upload step; it produced **no signed artifacts**. A green workflow result is therefore not evidence of a signed release.

Configure these values under **VoiceConnect-P2P → Settings → Secrets and variables → Actions**. Do not commit them or paste private key material into issues or chat.

**Android**
- `ANDROID_KEYSTORE_BASE64` — base64-encoded release keystore.
- `ANDROID_STORE_PASSWORD`
- `ANDROID_KEY_ALIAS`
- `ANDROID_KEY_PASSWORD`

**iOS**
- `IOS_DISTRIBUTION_CERTIFICATE_BASE64` — Apple Distribution .p12, base64-encoded.
- `IOS_DISTRIBUTION_CERTIFICATE_PASSWORD`
- `IOS_APP_STORE_PROFILE_BASE64` — App Store provisioning profile, base64-encoded.
- `IOS_TEAM_ID`
- `IOS_CI_KEYCHAIN_PASSWORD` — password for the ephemeral CI keychain.

The iOS profile must match bundle identifier `app.voiceconnect.p2p`, the Apple team, and the imported distribution identity. After configuring the secrets, rerun the signed-mobile workflow and require non-empty APK, AAB, and IPA artifacts plus the workflow's signature verification steps.

Desktop release packages are currently unsigned by the documented pipeline. Windows Authenticode signing and macOS Developer ID signing/notarization still require a configured publisher identity and a corresponding CI signing workflow.

## External-network communication acceptance

The current CI results cover builds and local protocol/unit tests only. They do **not** prove two physical devices can establish a session across independent NATs or complete TURN-only media relay. Release acceptance still requires:
1. Two independently networked devices (not two local processes on one runner), with build/version and platform recorded.
2. A reachable HTTPS rendezvous endpoint and a reachable STUN/TURN service.
3. A direct ICE run and a TURN-only run, each recording candidate gathering, connectivity checks, nominated pair, consent freshness, and media packet flow.
4. Negative tests for invalid/expired TURN credentials, denied peer approval, replayed signaling, and network interruption/reconnect.
5. Redacted logs and hashes for both peers, with no private keys, passwords, or live credentials in artifacts.

No external two-device/TURN-only acceptance evidence is attached to the current CI runs. These tests cannot be truthfully marked complete until the real endpoints, credentials, and two devices are available.
