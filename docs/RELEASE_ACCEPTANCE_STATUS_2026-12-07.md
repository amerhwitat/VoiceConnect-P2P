# Release acceptance status — 2026-12-07

This ledger distinguishes compilation/package CI from real-world peer connectivity acceptance.

## Source and build evidence

- Inspected source commit: `d28160a2cc492afe1dd1ba744e937abfb72500da`.
- Core build-and-test workflow run [47850338056](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47850338056): Linux, Windows and macOS jobs completed successfully.
- Packaging workflow run [47850338097](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47850338097): Windows and Linux packaging jobs succeeded and published artifacts; the macOS packaging job was cancelled. A retry was requested, but the workflow remains cancelled after the retry attempt; no macOS package was produced.
- Verified package SHA-256 values from the downloaded CI artifacts:
  - Windows MSI `voiceconnect-p2p-0.2.0-Windows-AMD64.msi`: `4f6abc7b53072cfe1510603951e392568329b9757f73726e80772e9672a00fe1`.
  - Windows ZIP `voiceconnect-p2p-0.2.0-Windows-AMD64.zip`: `c2ab90b8a7569804486288e337115f5df2d764b01ea673ca0b57998a07639a9d`.
  - Linux DEB `voiceconnect-p2p-0.2.0-Linux-x86_64.deb`: `a0d8b6f597d683518caab1d5128f34d1019623ffca7f821b712d0e9e1d755792`.
  - Linux TAR.GZ `voiceconnect-p2p-0.2.0-Linux-x86_64.tar.gz`: `5e162a7a6acb7400563b24bca148c9b2c4d1a299f41bb128365d5e86164c2de0`.
- Open PR #1 contains native C++ desktop GUI and cross-platform packaging changes. It remains draft/unmerged and is not yet a release certification.

## Acceptance blockers — not accepted

- Two physical peers tested across independent networks.
- TURN-only connectivity and restrictive NAT behaviour, with logs proving relay use.
- Real-world ICE gathering and candidate-pair diagnostics under independent network conditions.
- Verified audio capture/playback and device lifecycle on physical endpoints.
- Production macOS package result; retry did not complete successfully.
- Full video/screen-sharing implementation is not established by the current voice-only UI controls.
- Native C++ parity with all Electron client capabilities is not accepted solely by successful compilation.

## Required acceptance evidence

For each physical test, record peer OS/build hashes, network topology, ICE gathering result, selected candidate pair, whether TURN relay was used, call duration, audio device details, and logs from both peers. Keep credentials and TURN secrets out of committed logs. Do not report P2P or TURN-only as passed without this evidence.
