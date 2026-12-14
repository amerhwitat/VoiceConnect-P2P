# VoiceConnect past implementation consolidation — 2026-12-14

## Repository structure

The current VoiceConnect repository now carries two independently maintained implementations:

1. **Native C++ application and core** at the repository root: native desktop UI, native Android/iOS bridges, authenticated identity/secure-channel primitives, ICE checklist and libjuice adapter, room policy, wallet transaction-review scaffold, room-directory client and current CI/package workflows.
2. **Imported Electron/browser WebRTC client** under `clients/electron-webrtc/`: recovered from `amerhwitat/test` branch `feat/voiceconnect-p2p-camera`, source commit `e7991507d5c8284ed2e13729f049680c87a1e900`. It retains its own package manifest, lockfile, signaling server, WebRTC UI, Electron shell, TURN deployment templates, browser extensions, tests and chat companion clients.

The two are intentionally separate. The browser WebRTC media path has not been falsely represented as the native C++ media path.

## Additional historical work consolidated

- PR #13 persistent peer memory was reimplemented in the current Store as a bounded, opt-in cache of up to 512 peer IDs and last-known endpoints. Cached peers start offline and are only reconnect hints; they do not become trusted or approved.
- PR #14 local smart profile was reimplemented as opt-in aggregate counts for chat/call/room events. The previous small RNN is now stored and tested locally. It sees only event categories; it does not ingest message bodies, contact names or peer identities.
- PR #15 SmartRnn was restored as an isolated local next-action model with serialization tests. Existing proxy settings/transport support remain in the current native code; no VPN tunnel is claimed.
- PR #24's Electron discovery adapter and tests were restored at `electron/discovery-client.mjs`; the native room-directory client and Android/iOS directory UI already present in main were retained rather than overwritten with older snapshots.
- PR #25's short-lived TURN credential server and coturn deployment scaffold were already present in current main. The imported Electron client retains its own browser-side ICE/TURN integration and deployment templates.
- PR #30's peer-topology policy was ported into a separate bounded `PeerTopology` module with strict UTF-8 checks, HTTPS/explicit UDP endpoint policy, pending approval, explicit approval/revocation, anti-resurrection behavior and capacity limits.
- Earlier feature-manifest, artwork, backup/restore, native-discovery, unified-acceptance, topology and cross-platform adapter documentation/assets were restored from the older VoiceConnect branches.
- Wallet transaction review and the current native crypto/secure-channel/group-room work were already in the merged native branch and were preserved.

## Why some historical snippets were not promoted as security implementations

The generic `WorkflowStudio/collaboration/p2p/PeerProtocol` in `amerhwitat/general` checks peer IDs, sequence values and non-empty signature metadata, but explicitly delegates real cryptographic signature verification to an adapter. It is not a cryptographic transport and was not copied into the trusted native path.

The Kotlin `ConversationSync` sample in `amerhwitat/test` checks a SHA-256 message hash and sequence ordering, but it does not establish authenticated peer identity, verify a signature or encrypt transport. It remains historical reference material, not an implementation of secure messaging.

## Build and verification status

The native root C++ workflows and the imported Electron/WebRTC workflow are separate CI gates. The Electron workflow is configured to run `npm ci`, its full test suite, dependency audit checks and platform-specific packaging (Windows, Linux and macOS). Build artifacts are unsigned unless the platform signing identities are configured.

Passing unit tests or packaging does not prove real external connectivity. Production acceptance still requires:
- two physical devices on independent networks;
- authenticated signaling and peer approval;
- direct ICE checks and nominated candidate-pair evidence;
- a forced TURN-only run with actual relayed packets;
- camera/microphone permission and media-flow verification;
- signed Android/iOS releases and publisher-signed/notarized desktop packages where required.

No production TURN endpoint, production secrets, signing keys, Apple provisioning profile, Windows publisher certificate, macOS Developer ID identity or physical-device acceptance evidence was created by this consolidation.

## Imported-client security notes

The older browser client's `chat-crypto.js` derives AES-GCM keys from a user-supplied passphrase using PBKDF2 and a fixed application salt. It does not implement an authenticated per-peer key exchange, peer-bound key confirmation, forward secrecy, replay protection or key rotation. Treat it as an experimental shared-passphrase feature, not the native `SecureChannel` and not a claim of end-to-end authenticated messaging. The Ed25519 signed peer-record helper is a separate module and is not yet wired into every browser signaling or media handshake.

The prior source subtree did not contain its own license file, and its README asks maintainers to add a project license before redistribution. The import notes preserve this limitation. Confirm the rights-holder's intended license before distributing the Electron subproject or its installers.
