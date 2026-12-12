# VoiceConnect wallet and peer-to-peer asset transfer integration

**Status:** initial safe transaction-review module added; wallet providers, chain adapters, signing, broadcasting and UI are not yet integrated or accepted.

## Scope and user flow

VoiceConnect is a communication client, not a custodian or exchange. Users may share a public address or connect a wallet they control. A public address can be queried for public chain data; it does not prove that the chat participant controls that address.

The intended flow is:

1. User explicitly shares or imports a public address and selects its blockchain/network.
2. A read-only provider validates the address format and queries balance, token holdings and transaction history. Results must show provider, chain, block height/finality and retrieval time.
3. The sender selects an asset and enters an exact decimal amount. No floating-point amount arithmetic is permitted.
4. The adapter builds a transaction draft, estimates fees, simulates/preflights it, and resolves the recipient and network.
5. VoiceConnect displays a review containing chain, asset contract/mint, sender, recipient, amount, network fee, total debit, nonce/UTXO selection, quote expiry, simulation result and warnings.
6. The user approves the exact review digest in a wallet provider or hardware/external signer. The signer must independently display the transaction. Only then may a separately authorized adapter broadcast it.
7. The app records the transaction hash and tracks confirmation/replacement/failure. Never mark a transfer complete merely because a request was submitted.

Peer-to-peer means the app helps one user construct and send an on-chain transaction to another user's address. It is not an off-chain transfer, escrow, atomic cross-chain swap, or guarantee of receipt.

## Key custody and transaction safety

- Private keys and seed phrases never enter chat messages, rendezvous payloads, analytics, crash logs, push payloads, or repository files.
- Prefer WalletConnect / OS wallet providers / hardware signers. Any locally-held wallet must use platform secure storage (Android Keystore, Apple Keychain/Secure Enclave where supported) and a separately reviewed recovery design.
- Watch-only addresses are supported independently from signing capability.
- No automatic signing, chat-triggered sending, background signing, or "send on behalf of peer".
- Bind approval to an immutable transaction digest and invalidate it if chain, recipient, asset, amount, calldata, fee cap, nonce/UTXO set or quote changes.
- Display chain ID and token contract/mint, not ticker alone. Detect address poisoning, lookalike addresses, token impersonation, malicious approvals, unlimited allowances and fee-on-transfer tokens.
- Never infer a private key from an address or import brute-force/recovery code. Recovery is restore-and-verify with owner-supplied material only.
- Do not store API keys/RPC credentials in source. Operators configure providers and rate limits.

## Existing amerhwitat repository review

- `eth-key-check`: README documents Python, Node.js, Java, C++ and Apple tracks; public-address verification, public chain scans and owner-authorized operations through configured wallet software/already-signed transactions. This is the strongest local source to port after file-by-file license and test-vector review.
- `ChimeraIIOS`: `docs/CRYPTOGRAPHY_COIN_RESEARCH.md` and `docs/CRYPTO_UPSTREAMS_AND_PROVENANCE.md` catalogue Bitcoin, Ethereum, Litecoin/Dogecoin, Monero and Solana research, BIP-32/BIP-39/BIP-44, EIP-55 and candidate implementations. The docs explicitly distinguish research from an embedded wallet.
- `bruteforce`: `docs/CRYPTO_AI_BOUNDARY.md` defines restore-and-verify only and explicitly excludes seed guessing, address-targeted key enumeration, credential harvesting and unauthorized access. No such recovery code is imported.
- `keygen`, `general`, `test`: must be audited by source path, dependency manifest, license, test vectors and security boundary before selecting code. A repository name or catalogue entry is not evidence of a production wallet.
- No private keys, mnemonic phrases, wallet passwords, provider API keys, or server accounts are copied from any repository.

## Open-source upstream candidates (not vendored merely by reference)

| Area | Candidate | Intended use | Integration rule |
|---|---|---|---|
| Multi-chain signing | [WalletConnect Wallet SDK](https://docs.walletconnect.com/wallets) | Connect external wallets and request explicit signing | Platform-specific SDK and project configuration; no custody by VoiceConnect |
| Native chain primitives | [OKX Go Wallet SDK](https://github.com/okx/go-wallet-sdk) | Chain-specific address/transaction serialization and offline signing reference | MIT; evaluate modules individually, fuzz and verify published vectors before vendoring |
| JS chain primitives | [OKX JS Wallet SDK](https://github.com/okx/js-wallet-sdk) | Electron/web chain adapter candidate | Audit exact packages, transitive dependencies and licenses |
| Bitcoin | Bitcoin Core / bitcoinjs ecosystem | UTXO, PSBT, fee and transaction verification | Keep PSBT signing external where possible |
| EVM | viem / ethers ecosystem | JSON-RPC, ERC-20, EIP-1559 transaction preparation | Validate chain ID, contract and simulation; external signer |
| Solana | Solana SDK / wallet adapter ecosystem | Account and SPL token operations | Validate cluster and mint; external signer |

No upstream code is copied by this document. Pin versions/commits, preserve notices, produce an SBOM, run dependency scans and obtain security review before incorporation. "All coins" is not a finite support promise: chain adapters must declare tested networks and asset standards.

## Adapter API contract

Implement platform adapters behind a common interface:

- `list_supported_networks()`
- `validate_address(chain_id, address)`
- `get_native_balance(chain_id, address, block_tag)`
- `get_token_balances(chain_id, address)`
- `get_transaction_history(chain_id, address, cursor)`
- `prepare_transfer(request)`
- `simulate_transfer(draft)`
- `estimate_fee(draft)`
- `request_external_signature(draft, immutable_digest)`
- `broadcast_signed_transaction(signed_payload)`
- `get_transaction_status(chain_id, tx_hash)`

The provider must report chain identity, block height, finality, source endpoint and timestamp. The interface must distinguish read-only public queries from privileged signing/broadcast calls.

## Current code in this change

- `src/wallet/transaction_review.hpp/.cpp`: a dependency-free C++17 validation/review model. It rejects missing network/asset/recipient fields, malformed or zero decimal amounts, expired quotes and failed simulation. It never signs or broadcasts.
- `tests/wallet_review_test.cpp`: positive and negative review tests.
- This is not yet wired to the desktop/mobile UI, chain RPCs, external signer or live transaction path. Do not claim wallet sending is implemented.

## IRC feature parity backlog

The IRC-inspired chat feature set is tracked separately from blockchain wallet logic:

- multi-server profiles, TLS, SASL (PLAIN only over TLS, EXTERNAL, SCRAM where server supports it), certificate validation and reconnect/backoff;
- channel join/part/topic/modes, invite, ban/exception lists, nick changes, away, WHO/WHOIS/WHOWAS, MOTD, server info and capability negotiation;
- private messages, notices, CTCP compatibility with safe handling, DCC disabled by default and explicit user confirmation;
- bouncer/history sync, multi-device presence, unread markers, message search, logs/export, ignore lists, moderation, operator roles and rate limits;
- IRCv3 message tags, server-time, batch, echo-message, labeled-response, SASL, account-notify, away-notify, chghost, typing and read-marker extensions where supported;
- mobile background reconnect/push, notification privacy, accessibility, Arabic RTL/BiDi and message direction isolation.

Do not silently bridge IRC networks or expose private channels. User must configure their own server/account; no third-party IRC credentials are copied. Existing VoiceConnect room signaling remains distinct from interoperable IRC until protocol adapters and interoperability tests pass.

## Acceptance gates

- deterministic address/transaction vectors per chain family; invalid-checksum, wrong-chain, malformed-token and precision tests;
- read-only address exploration tested against self-hosted/testnet nodes and documented public providers;
- signing approval tamper tests proving any changed field invalidates approval;
- no secrets in logs, telemetry, crash dumps, backups or test artifacts;
- hardware/external signer tests; transaction simulation and malicious-contract warnings;
- two-user transfer on testnets first, then optional mainnet with explicit user approval;
- Android Keystore and iOS Keychain lifecycle tests; signed IPA requires operator Apple certificates/profiles;
- desktop, Android, iOS and all three OS shells use the same reviewed adapter contract, with platform-specific secure signing bridges;
- independent security audit before describing this as a production wallet.

## Current non-goals

No automatic cross-chain swap/bridge, custody, fiat exchange, coin exchange rate guarantee, seed phrase recovery guessing, private-key cracking, peer-controlled signing, copied hosted accounts, or bundled shared RPC credentials.
