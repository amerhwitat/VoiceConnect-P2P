# Imported prior Electron/WebRTC implementation

This subproject preserves the earlier browser/Electron VoiceConnect implementation from `amerhwitat/test`, branch `feat/voiceconnect-p2p-camera` (source commit `e7991507d5c8284ed2e13729f049680c87a1e900`). It is kept separate from the native C++ application at the repository root so the two implementations can be built and tested independently.

## Included implementation

- Browser WebRTC mesh audio/video, camera/microphone controls, screen sharing, reconnect/ICE restart and selected candidate-pair diagnostics.
- Node HTTP/WebSocket signaling service, room-scoped invitations, rate limits and origin checks.
- Consent-based local peer directory, privacy controls and trusted HTTPS directory federation.
- Server-issued short-lived coturn REST credentials, STUN/TURN configuration and relay-only diagnostic mode.
- File-transfer channel and explicit save-dialog handling in Electron.
- Electron desktop shell, Windows DirectX 11/OpenGL ANGLE variants, Windows installer/portable packaging, Linux AppImage/deb and macOS DMG/ZIP configuration.
- Chromium and Firefox extension scaffolds.
- Python, Java and C++ UTF-8 chat companion clients. These are chat-only clients, not native WebRTC media implementations.
- Unit/integration tests, Windows GUI click smoke script, Docker/Caddy/coturn deployment templates and Hetzner Terraform examples.

## Build and test

Run from this directory:

```sh
npm ci
npm test
npm run build:win       # on Windows
npm run build:linux     # on Linux
npm run build:mac       # on macOS
```

The parent repository workflow `.github/workflows/electron-webrtc.yml` runs tests and builds platform packages on their corresponding GitHub-hosted runners. The older source project required Node.js 24 or newer.

## Boundaries

- This is an imported prior implementation, not a claim that its media path is fully integrated with the native C++ `SecureChannel` or native ICE transport.
- Browser WebRTC media uses browser-managed DTLS-SRTP; it is separate from the native C++ media path.
- The signaling service and coturn deployment files are templates. No production service, domain, TURN secret, certificate, cloud account or live relay has been configured by this import.
- The peer registry stores observed IP information only when the owner explicitly consents. Treat registry files as sensitive, restrict access and apply retention/deletion policy.
- Unit tests and CI packaging do not prove physical-device connectivity across independent NATs. External two-device, direct ICE and forced TURN-only acceptance remain release gates.
- The imported Java/Python/C++ clients provide chat protocol examples only. They do not provide camera, microphone, WebRTC, TURN or native secure-channel parity.
- The DirectX 11 variant selects Chromium's ANGLE D3D11 backend; it is not a native Direct3D renderer rewrite.

Use the current repository's release evidence and workflows for current status. The historical `RELEASE_GATE_STATUS.md` below is preserved as provenance only and is not current acceptance evidence.

## License provenance

The source subproject README states that the earlier VoiceConnect project had no project license and asks maintainers to add one before redistribution. No separate license file was present in the imported `voiceconnect-p2p` subtree. Confirm the rights-holder's intended license and add an explicit license before redistributing this subproject or shipping it to third parties. The parent repository's license, if any, should not be assumed to automatically relicense separately authored historical code.

CI validation is tracked by the parent repository's Electron/WebRTC cross-platform workflow; this note is intentionally kept inside the subproject so changes to its source trigger that workflow.
