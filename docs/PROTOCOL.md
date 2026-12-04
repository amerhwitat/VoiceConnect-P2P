# VoiceConnect P2P Wire & IPC Protocol — v1.0

## 1. Identity

Every account is identified by a GUID (RFC 4122 v4, lowercase hex with dashes).

```
Account := {
  "guid":     "3f2504e0-4f89-41d3-9a0c-0305e82c3301",
  "nickname": "Nova",
  "avatar":   "<base64 PNG|empty>",
  "created":  1767254400
}
```

Accounts are stored locally under `~/.voiceconnect/accounts.json`; active
profile, contacts, lobbies, and settings use separate files in that directory.
Implementations must create files with user-only permissions where supported
and validate imported data before persistence.

## 2. UDP wire format (little-endian)

All datagrams start with a 24-byte header:

| off | size | field | notes |
|---|---:|---|---|
| 0 | 4 | magic | 0x5643484D ("VCHM") |
| 4 | 1 | version | 1 |
| 5 | 1 | type | packet type |
| 6 | 2 | flags | reserved; encryption must not be claimed until implemented |
| 8 | 4 | seq | per-sender monotonic counter |
| 12 | 4 | timestamp_ms | sender wall clock ms |
| 16 | 8 | src_guid_low | first 8 bytes of sender GUID |

Packet types: VOICE, PING, PONG, DISCOVER, DISCOVER_REPLY, LOBBY_ANNOUNCE,
LOBBY_QUERY, CONTACT_REQ, CONTACT_CARD, TEXT, BYE (numeric assignments are
specified in the initial protocol draft and must be kept stable).

## 3. Discovery

Discovery may use opt-in LAN broadcast/multicast, known user-provided peers,
and explicitly configured bootstrap/relay services. It must be bounded,
rate-limited, and cancellable. Do not sweep arbitrary public address ranges.
A thread pool may use available CPU resources, but must have a configured cap
and must not multiply network traffic without limit. Internet discovery requires
reachable bootstrap/relay infrastructure or known peers; it cannot enumerate
all peers on the internet.

## 4. Contact card

Contact cards carry GUID, nickname, optional avatar, endpoints, and timestamps.
Treat received cards as untrusted input: validate lengths, UTF-8, GUID, endpoint
syntax, and image limits; require user consent before replacing local contacts
or opening shared media. Contact exchange should be authenticated and encrypted
before exposing personal contact data on public networks.

## 5. Engine IPC (GUI <-> engine daemon)

The engine listens on TCP 127.0.0.1:<ipc_port> (default 43150). Messages are
newline-delimited UTF-8 JSON with `id`, `op`, and optional `args`.

Example requests:
```json
{"id":1,"op":"hello"}
{"id":2,"op":"account.get"}
{"id":3,"op":"settings.get"}
{"id":4,"op":"settings.set","args":{"voice_port":43000}}
{"id":5,"op":"discovery.start"}
{"id":6,"op":"contacts.list"}
{"id":7,"op":"lobbies.list"}
{"id":8,"op":"call.status"}
{"id":9,"op":"render.set_backend","args":{"backend":"opengl"}}
{"id":10,"op":"render.set_backend","args":{"backend":"auto"}}
```

Every operation must return a correlated success/error response. Unknown
operations, invalid fields, and invalid port ranges must produce explicit errors.

## 6. Configurable ports

| purpose | default | key |
|---|---:|---|
| Voice UDP | 43000 | voice_port |
| Discovery UDP | 43100 | discovery_port |
| Lobby UDP | 43110 | lobby_port |
| Engine IPC TCP | 43150 | ipc_port |

Ports must be validated (1–65535), checked for conflicts, and changes applied
with clear restart/rebind status.

## 7. Audio and legacy reference

PCM16LE mono 16 kHz is the initial proposed wire format. Production audio
requires implemented capture/playback adapters, jitter handling, resampling,
and transport security. The legacy DXSDK 9 VoiceConnect sample is historical
behavioral guidance only; this protocol does not claim DirectPlay compatibility.
