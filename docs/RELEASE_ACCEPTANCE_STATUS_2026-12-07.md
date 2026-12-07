# Release acceptance status — 2026-12-07

This ledger distinguishes compilation/package CI from real-world peer connectivity acceptance.

## Source and build evidence

- Inspected source commit: `d28160a2cc492afe1dd1ba744e937abfb72500da`.
- Core build-and-test workflow run [47850338056](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47850338056): Linux, Windows and macOS jobs completed successfully.
- Packaging workflow run [47850338097](https://github.com/amerhwitat/VoiceConnect-P2P/actions/runs/47850338097): Windows and Linux packaging jobs succeeded and published artifacts; the macOS packaging job was cancelled. A retry of the cancelled macOS job has been requested; its result is pending.
- Open PR #1 contains native C++ desktop GUI and cross-platform packaging changes. It remains draft/unmerged and is not yet a release certification.

## Acceptance blockers — not accepted

- Two physical peers tested across independent networks.
- TURN-only connectivity and restrictive NAT behaviour, with logs proving relay use.
- Real-world ICE gathering and candidate-pair diagnostics under independent network conditions.
- Verified audio capture/playback and device lifecycle on physical endpoints.
- Production macOS package result; the previous packaging job was cancelled and retry is pending.
- Full video/screen-sharing implementation is not established by the current voice-only UI controls.
- Native C++ parity with all Electron client capabilities is not accepted solely by successful compilation.

## Required acceptance evidence

For each physical test, record peer OS/build hashes, network topology, ICE gathering result, selected candidate pair, whether TURN relay was used, call duration, audio device details, and logs from both peers. Keep credentials and TURN secrets out of committed logs. Do not report P2P or TURN-only as passed without this evidence.
