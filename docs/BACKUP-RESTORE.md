# VoiceConnect P2P backup and restore

The core Store exposes a portable, versioned JSON snapshot:

- `Store::exportBackup(path, &error)` writes accounts (including profile avatars), active account, settings, contacts (including contact avatars), and chat history.
- `Store::restoreBackup(path, false, &error)` validates the complete document before replacing application state. It atomically replaces each state file and attempts rollback if a later file write fails.
- Proxy username/password are excluded from exported backups. By default restore preserves the destination device's current proxy credentials. Passing `restoreSecrets=true` permits importing credentials from a trusted backup.

Format identifier: `voiceconnect-p2p-backup`; version: `1`.

Backups are JSON and are not encrypted. Store them in a private location and do not share them publicly: they contain profile identifiers, contacts, avatars, and chat history. This first core implementation does not yet provide scheduled backups, cloud sync, archive encryption, UI controls, or platform-specific file pickers.
