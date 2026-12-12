# Previous mobile build artifact provenance

These files are preserved as historical build evidence and GUI/source baselines.
They are not the outputs of the current rebuild branch.

| Build | Actions run | Artifact ID | Contents | SHA-256 |
|---|---:|---:|---|---|
| Initial Android debug APK | [48144783694](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/48144783694) | 16207387771 | `VoiceConnect-P2P-debug.apk` | `14c1c96b986ad228a76af9bcb7139e8defd4c8978e7b4f7e4ecf8acc96a32c8e` |
| Discovery UI Android debug APK | [49019641124](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/49019641124) | 16635822552 | `app-debug.apk` | `2a1753f4698ccb19435cbfcb51c4291c05b985dfc6650f3e14e7d7388e2f6e04` |
| Discovery UI iOS unsigned candidate | [49019641124](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/49019641124) | 16635268784 | `VoiceConnect-P2P-iOS-unsigned.ipa` | `7c87be53615d22659dbfbd547726e7edc47c6b3f0500cc277e9fc8d02fca41fe` |

## Reuse in the current rebuild

The current branch reuses the native GUI source and core integration from the
previous mobile work, including the peer list, discovery, chat, call controls,
HTTPS room/peer directory forms, bounded directory parsing, and pending-peer
cache display. It also restores the missing Android JNI entry points for
`mergeRoomDirectory` and `mergePeerDirectory`.

The old APK/IPA files are deliberately not checked into Git as binaries.
They remain reproducible historical Actions artifacts; the current branch
builds new binaries from source and uploads new Actions artifacts.

## Artifact status

- The first two Android builds are debug APKs, not Play Store release packages.
- The iOS artifact is an unsigned IPA-shaped ZIP candidate. It cannot be
  installed on a physical iPhone until signed and provisioned by Apple.
- None of these artifacts proves physical-device acceptance, two-device
  calling, production ICE/TURN connectivity, or production identity security.
