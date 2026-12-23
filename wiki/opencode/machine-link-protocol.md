# Machine Link Protocol (remote tool execution)

> Sources: anomalyco/opencode packages/core/src/machine and protocol/groups/machine @ 2.4.3, 2026-12-02; project work log, 2026-12-04
> Raw: [machine link sources](../../raw/opencode/machine-link-protocol-sources.md); [Phase 5 worker log](../../raw/port/2026-12-04-phase5-worker-log.md); [Phase 5 processes log](../../raw/port/2026-12-04-phase5-processes-log.md); [Output file](../../raw/port/2026-12-23-worker-output-file.md)
> Updated: 2026-12-23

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
- `hello.capabilities` lists optional features. With `output-file` the home sends `start.outputFile`: the worker creates that new file, writes stdout and stderr to it merged, sends no `output`, and the `exit` carries `bytes`, `lines` and maybe `outputError`. OpenCode 2.6.7 runs commands only on workers that have it.
- Processes: `start` {argv, cwd, env, stdin}, `stdin`, `attach`, `kill`, `release`; replies `started`, `failed`, `output`, `exit`.
- Peer tunnels: `peer-accept`, `peer-connect`, `peer-send`, `peer-receive`, `peer-allow`, `peer-forward`, `peer-revoke`, `peer-close` (optional for AROS v1).

## Home-side rules found while porting

- The handshake has a 10-second deadline, and a refusal closes the carrier without a reason.
- A join string is spent on the first try, success or not, and expires after about 5 minutes.
- The home pings each link every 30 seconds and drops one it has not heard from for a whole interval; any pong, ping or message counts. A worker that only waits for traffic from the home can still fall silent (after a process the home sends attach and release and then nothing), so the worker should ping whenever it has itself sent nothing for a while.
- The server's file routes take only local locations; a machine's files are reached by the agent's tools with `name:/path` paths.
- Commands: the home sends `argv = [shell, "-c", command]`, with the shell the hello names, or `sh` when it names none.
- File calls follow upstream's local environment: write makes parent folders, remove is recursive and quiet, mkdir makes parents, stat does not follow a final symlink.

## AROS mapping notes

- Paths: worker must present POSIX-style paths to the home and map them to AROS `VOL:dir/file` (never `/` right after a colon).
- Processes: AROS has no fork. The worker names `AmigaShell` as its shell and runs the line with `SystemTags()` from a runner process, output to a file in T: that it reads as it grows, stdin from `PIPE:`. Signals map to `SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D` sent to the shell process whose `pr_COS` is that file.
- Crypto: X25519, AES-GCM and SHA-256 come from mbedTLS (AROS core `workbench/libs/mbedtls`) or OpenSSL (contrib); mbedTLS has no Ed25519, so use OpenSSL 3 or vendor Monocypher for signatures.

## See Also

- [Phase 5 Machine Worker](../port/phase5-worker.md)
- [Porting strategy](../port/porting-strategy.md)
- [AROS core Zune and libs](../aros/aros-core-zune-and-libs.md)
