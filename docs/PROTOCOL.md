# VoiceConnect P2P Wire & IPC Protocol — v1.0

## 1. Identity

Every account is identified by a GUID (RFC 4122 v4, lowercase hex with dashes).

```
Account := {
  "guid":     "3f2504e0-4f89-41d3-9a0c-0305e82c3301",
  "nickname": "Nova",            // may embed a #<guid8> tag for uniqueness: "Nova#0305e82c"
  "avatar":   "<base64 PNG|empty>",  // optional photo; if empty, GUI renders a generated identicon from the GUID
  "created":  1767254400
}
```

Accounts are stored locally under `~/.voiceconnect/accounts.json`; the active
account under `~/.voiceconnect/profile.json`, contacts under
`~/.voiceconnect/contacts.json`, lobbies under `~/.voiceconnect/lobbies.json`,
settings under `~/.voiceconnect/settings.json`.

## 2. UDP wire format (little-endian)

All datagrams start with a 24-byte header:

| off | size | field              | notes                                   |
|-----|------|--------------------|-----------------------------------------|
| 0   | 4    | magic              | 0x5643484D ("VCHM")                      |
| 4   | 1    | version            | 1                                        |
| 5   | 1    | type               | packet type (below)                      |
| 6   | 2    | flags              | bit0 encrypted (future)                  |
| 8   | 4    | seq                | per-sender monotonic counter              |
| 12  | 4    | timestamp_ms       | sender wall clock ms                     |
| 16  | 8    | src_guid_low       | first 8 bytes of sender GUID as uint64   |

### Packet types

| id | name            | payload (after header)                                   |
|----|-----------------|-----------------------------------------------------------|
| 1  | VOICE           | uint16 sample_rate, uint16 channels, uint16 samples, PCM16LE data |
| 2  | PING            | empty                                                     |
| 3  | PONG            | echo of PING timestamp_ms                                 |
| 4  | DISCOVER        | uint16 ipc_port (TCP), uint8 nick_len, nickname UTF-8, uint8 status |
| 5  | DISCOVER_REPLY  | same as DISCOVER plus last_seen_lobby_id                  |
| 6  | LOBBY_ANNOUNCE  | uint32 lobby_id, uint8 name_len, lobby name UTF-8, uint16 cur_members, uint16 max_members, uint8 open |
| 7  | LOBBY_QUERY     | empty (sent to known peers/servers)                      |
| 8  | CONTACT_REQ     | empty — request the peer's contact card                   |
| 9  | CONTACT_CARD    | uint16 json_len, JSON contact card (see §3)              |
| 10 | TEXT            | uint16 len, UTF-8 message                                |
| 11 | BYE             | empty                                                    |

### Discovery (hardware-parallel)

The engine runs a discovery thread pool sized `std::thread::hardware_concurrency()`.
Probes are sent in parallel to:
  * UDP broadcast 255.255.255.255:<discovery_port>
  * Multicast group 239.255.42.99:<discovery_port>
  * Every address of every local interface's subnet (x.x.x.1..254 sweep)
  * Every entry in the user's known-peers list (IP[:port], domain resolution supported)
  * Every entry in configured internet bootstrap servers

A discovered peer that answers DISCOVER with DISCOVER_REPLY is added to the peer
cache (IP, ports, GUID, nickname, status). Lobbies are collected from
LOBBY_ANNOUNCE datagrams (both periodic announces by hosts and replies to
LOBBY_QUERY).

## 3. Contact card (JSON, exchanged via CONTACT_CARD)

```json
{
  "guid": "3f2504e0-...",
  "nickname": "Nova#0305e82c",
  "avatar": "<base64 PNG or empty>",
  "endpoints": [{"ip": "192.168.1.42", "voice_port": 43000, "ipc_port": 43001, "last_seen": 1767254400}],
  "note": "optional user note",
  "signed_at": 1767254400
}
```

Contacts persist locally; import/export via file and via the CONTACT_REQ/CARD
exchange over UDP.

## 4. Engine IPC (GUI <-> engine daemon)

The engine daemon `voiceconnect-engine` listens on TCP 127.0.0.1:<ipc_port>
(default 43150). Lines of JSON, `\n`-terminated, UTF-8. Every message has
`"id"` (client-side counter echoed in replies), `"op"` and `"args"`.

Requests:
  {"id":1,"op":"hello"}                                  → version, platform, render backends, cpus
  {"id":2,"op":"account.get"}                            → active account
  {"id":3,"op":"account.create","args":{"nickname":"Nova","avatar_b64":""}}
  {"id":4,"op":"account.set","args":{"guid":"...","nickname":"...","avatar_b64":"..."}}
  {"id":5,"op":"settings.get"} / {"op":"settings.set","args":{...}}
  {"id":6,"op":"discovery.start"} / {"op":"discovery.stop"}
  {"id":7,"op":"discovery.status"}                        → peers found, ranges, threads
  {"id":8,"op":"contacts.list"}                           → all known contacts
  {"id":9,"op":"contacts.add","args":{contact card}}
  {"id":10,"op":"contacts.remove","args":{"guid":"..."}}
  {"id":11,"op":"contacts.export","args":{"path":"..."}} / contacts.import
  {"id":12,"op":"contact.request","args":{"guid":"..."}}  → sends CONTACT_REQ via UDP
  {"id":13,"op":"lobbies.list"}                           → known lobbies
  {"id":14,"op":"lobby.host","args":{"name":"Room","max":16,"open":true}}
  {"id":15,"op":"lobby.join","args":{"lobby_id":42}}
  {"id":16,"op":"lobby.leave"}
  {"id":17,"op":"call.start","args":{"guid":"..."}}        → P2P voice session
  {"id":18,"op":"call.stop"}
  {"id":19,"op":"call.status"}                            → state, peers, latency, loss
  {"id":20,"op":"render.set_backend","args":{"backend":"opengl|directx|software"}}
  {"id":21,"op","render.set_backend","args":{"backend":"auto"}}
  {"id":22,"op":"levels"}                                 → 64-band levels + waveform samples (last)
  {"id":23,"op":"text.send","args":{"guid":"...","text":"hi"}}
  {"id":24,"op":"ping_targets","args":{"targets":[...]}}  → parallel ICMP-less UDP ping sweep

Events (engine → GUI, `op` begins with "evt."):
  {"op":"evt.peer_found","args":{...}}   {"op":"evt.peer_lost",...}
  {"op":"evt.lobby_found",...}           {"op":"evt.lobby_closed",...}
  {"op":"evt.contact_card",...}          {"op":"evt.text",...}
  {"op":"evt.call_state",...}            {"op":"evt.call_levels",...}
  {"op":"evt.log","args":{"level":"info","msg":"..."}}

## 5. Ports (user-changeable in settings)

| purpose            | default | config key     |
|--------------------|---------|----------------|
| Voice UDP          | 43000   | voice_port     |
| Discovery UDP      | 43100   | discovery_port |
| Lobby announce UDP | 43110   | lobby_port     |
| Engine IPC TCP     | 43150   | ipc_port       |

## 6. Audio

PCM16LE mono 16 kHz on the wire (32 kB/s). Sample rate adaptation happens at
endpoints; the engine resamples 48k device audio to 16k and back. Opus may be
added later behind flag bit0 (encrypted) — the header reserves room.
