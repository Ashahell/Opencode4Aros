# Machine Link Protocol (remote tool execution)

> Sources: anomalyco/opencode packages/core/src/machine and protocol/groups/machine @ 2.4.3, 2026-12-02
> Raw: [machine link sources](../../raw/opencode/machine-link-protocol-sources.md)
> Updated: 2026-12-02

## Overview

OpenCode 2.x lets the home server drive other "machines": a worker dials the server over a WebSocket at `/api/experimental/machine/link`, authenticates with Noise, then serves file-system and process requests. This is how an AROS box can host the files and commands the agent works on while the engine runs elsewhere. The surface is small enough to implement natively in C.

## Handshake

- Suite: `Noise_XX_25519_AESGCM_SHA256`, worker = initiator.
- Each side signs its per-connection Noise static key with a long-term Ed25519 identity. Messages are fixed size: 32, 192, 193 bytes.
- First contact carries a join secret; reconnects send zeros in its place. Machine names match `^[a-z][a-z0-9-]{1,62}$` and are not `local`.
- Ciphers rekey every 2^20 messages.

## Framing

- One Noise transport message per carrier message; plaintext = tag byte + piece of UTF-8 JSON.
- `0x00` final, `0x01` more (pieces of exactly 65,518 bytes). Max frame 65,535 bytes; max message `160 * 1024 * 1024`.
- Any decrypt/decode/validate failure ends the link.

## Wire messages (`protocol: Schema.Literal(3)`)

- `hello` / `hello-refused`, `update`.
- File system (`type: "fs"`, `req` id): `stat`, `list`, `remove`, `mkdir`, `read`, `write`, `append`, `move`. Errors: `not_found`, `failed`, `wrong_kind`.
- Processes: `start` {argv, cwd, env, stdin}, `stdin`, `attach`, `kill`, `release`; replies `started`, `failed`, `output`, `exit`.
- Peer tunnels: `peer-accept`, `peer-connect`, `peer-send`, `peer-receive`, `peer-allow`, `peer-forward`, `peer-revoke`, `peer-close` (optional for AROS v1).

## AROS mapping notes

- Paths: worker must present POSIX-style paths to the home and map them to AROS `VOL:dir/file` (never `/` right after a colon).
- Processes: AROS has no fork; use `SystemTags()`/`CreateNewProc` with pipes (`PIPE:`) for stdout and stdin. Signals map to `SIGBREAKF_CTRL_C`.
- Crypto: X25519, AES-GCM and SHA-256 come from mbedTLS (AROS core `workbench/libs/mbedtls`) or OpenSSL (contrib); mbedTLS has no Ed25519, so use OpenSSL 3 or vendor Monocypher for signatures.

## See Also

- [Porting strategy](../port/porting-strategy.md)
- [AROS core Zune and libs](../aros/aros-core-zune-and-libs.md)
