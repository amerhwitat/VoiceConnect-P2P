# Desktop UI guide

The window is an undecorated, draggable surface with four regions:

1. **Top bar** — brand, connection pill (state and online peers), language
   toggle, settings toggle, minimise/close.
2. **Left rail** — Network & connection (local IP, public IP, NAT class, ICE
   state with candidate count, *Retry* and *ICE diagnostics*), Global room
   card, peer list with presence dots, contacts and rooms.
3. **Centre** — room header with voice/video/screen controls, message bubbles
   (own messages right-aligned), composer with emoji, mute and send, and the
   transport hint (`Enter` sends).
4. **Right panel** — three tabs:
   - **Network**: IP family (IPv4 preferred by default), ports, STUN list,
     TURN, signalling URL, proxy, *Apply & restart services*.
   - **Audio**: capture/playback devices, mic gain, noise gate, push-to-talk,
     live input meter.
   - **Appearance**: accent palette, window opacity, interface scale,
     right-to-left layout, language.

## Language and Arabic

English and Arabic share one font atlas: DejaVu Sans provides Latin, Amiri
provides Arabic and is merged at the same size. Arabic text is shaped with
Unicode presentation forms (isolated/final/initial/medial, lam-alef ligatures)
and reordered right-to-left while Latin and numeric runs keep their order.
Selecting Arabic sets `rtl`, which mirrors the rail and settings panel.

Fonts are licensed under the SIL Open Font License; see `assets/fonts/OFL.txt`.

## Keyboard

| Key | Action |
| --- | --- |
| `Enter` | send message |
| `Tab` | move focus between controls |
| `Esc` | close a modal |

## Screenshot / kiosk mode

```
voiceconnect --screenshot ui.png --demo --lang ar --frames 4 --no-engine
```

Renders offscreen and writes a PNG; used by CI to prove the interface builds
and draws on a headless runner.
