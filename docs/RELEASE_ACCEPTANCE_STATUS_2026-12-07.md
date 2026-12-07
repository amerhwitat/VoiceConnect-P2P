# Release acceptance status — 2026-12-07

This ledger distinguishes compilation/package CI from real-world peer connectivity acceptance.

## Source and build evidence

- Inspected source commit: `d28160a2cc492afe1dd1ba744e937abfb72500da`.
- Core build-and-test run [47850338056](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47850338056): Linux, Windows and macOS jobs passed.
- Latest core PR run [47880624233](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47880624233): Linux, Windows and macOS jobs passed.
- Latest packaging PR run [47880624391](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47880624391): Windows and Linux packaging passed; macOS packaging was cancelled. A retry of the cancelled macOS job was requested; its result must be checked before claiming a macOS artifact exists.
- Verified package SHA-256 values from downloaded CI artifacts:
  - Windows MSI `voiceconnect-p2p-0.2.0-Windows-AMD64.msi`: `4f6abc7b53072cfe1510603951e392568329b9757f73726e80772e9672a00fe1`.
  - Windows ZIP `voiceconnect-p2p-0.2.0-Windows-AMD64.zip`: `c2ab90b8a7569804486288e337115f5df2d764b01ea673ca0b57998a07639a9d`.
  - Linux DEB `voiceconnect-p2p-0.2.0-Linux-x86_64.deb`: `a0d8b6f597d683518caab1d5128f34d1019623ffca7f821b712d0e9e1d755792`.
  - Linux TAR.GZ `voiceconnect-p2p-0.2.0-Linux-x86_64.tar.gz`: `5e162a7a6acb7400563b24bca148c9b2c4d1a299f41bb128365d5e86164c2de0`.
- The current ICE implementation performs bounded host/STUN gathering and NAT classification. The source documentation explicitly says TURN relay allocation, ICE connectivity checks and nomination are **not implemented**; TURN settings are stored/reported only. TURN-only operation is therefore not available and must not be reported as a passing test.
- Open PR #1 contains native C++ desktop GUI and cross-platform packaging changes. It remains draft/unmerged and is not release certification.

## Acceptance blockers — not accepted

- Implement TURN Allocate/CreatePermission/ChannelBind and relay candidates.
- Implement peer-candidate ICE connectivity checks, nomination and trickle ICE exchange.
- Two physical peers tested across independent networks.
- TURN-only connectivity and restrictive NAT behaviour, with logs proving relay use.
- Verified audio capture/playback and device lifecycle on physical endpoints.
- Successful production macOS package result.
- Full video/screen-sharing implementation is not established by current voice-only UI controls.
- Native C++ parity with all Electron client capabilities is not accepted solely by successful compilation.

## Required acceptance evidence

For each physical test, record peer OS/build hashes, network topology, ICE gathering result, selected candidate pair, whether TURN relay was used, call duration, audio device details, and logs from both peers. Keep credentials and TURN secrets out of committed logs. Do not report P2P or TURN-only as passed without this evidence.
