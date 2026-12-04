# Phase 5 slice 1 log: AROS machine worker (link, hello, file calls)

> Source: project work log (this repository) and upstream sources in `upstream/packages` (v2.4.3)
> Collected: 2026-12-04
> Published: 2026-12-04

## Upstream facts used

- `packages/core/src/machine/wire.ts`: `FileCall` is `stat`, `list`, `remove`, `mkdir` (path), `read` (path, optional range {offset, length}), `write`/`append` (path, bytes), `move` (from, to); every call and reply carries `req`. Replies: `ok: true` with `result` null, FileInfo `{type, size, mtimeMs}`, an array of `{name, type}`, or `{info, bytes}`; `ok: false` with `error {kind: not_found|failed, message}` or `{kind: wrong_kind, message, actual}`. FileType is `file`, `directory`, `symlink`, `other`. Bytes are base64.
- The hello: `protocol` 3, `os` (Node's name), `arch`, `home` (an absolute POSIX path), `instance`, `processes`, optional `shell` and `links`.
- `packages/core/src/environment/local.ts`: write makes parent folders (`fs.mkdir(path.dirname(value), { recursive: true })`), remove is `fs.rm(value, { recursive: true, force: true })`, mkdir is recursive, move into an existing folder keeps the name, stat is lstat, read and list follow symlinks.
- `packages/server/src/handlers/machine.ts`: `const PING = "30 seconds"`; "A peer not heard from since the last ping is gone, so within two of these."
- `packages/core/src/machine/link.ts`: `const DEADLINE = "10 seconds"` for the handshake; any refusal closes the carrier without saying why.
- `packages/core/src/machine/machines.ts` (join): the secret is "Spent on the try, not on success: one join string pairs one worker, whatever happens next."
- A join string from `POST /api/experimental/machine {name, reach:[{type:"url", url}]}` expired 299.99 s after it was made.
- `GET /api/experimental/machine` lists `{id, status}`; a worker that is linked shows `{"type":"online","os":"aros","arch":"x86_64","connection":{"type":"websocket"}}`; one never joined shows `{"type":"unpaired"}`.
- The server's file routes (`/api/fs/list`, `/api/fs/read/*`, `/api/experimental/fs/write`) take only local locations: `location[directory]=ocw:/tmp/...` answered `LocationNotFoundError`. A machine's files are reached by the agent's tools with `name:/path` paths (`core/src/environment/path.ts`).
- The worker program is not in the monorepo; `packages/core/test/fixture/machine-worker.ts` is a test stand-in.

## What was built

- `ocore/src/oc_mfs.c` (`oc_mfs_call`, `oc_mfs_native`, `oc_mfs_posix`, base64 on OpenSSL): the file calls with the local.ts semantics, on POSIX calls (AROS posixc accepts AROS paths). POSIX to AROS: `/VOL/a/b` -> `VOL:a/b`, `/VOL` -> `VOL:`, `.` and `..` resolved, `~` from the hello's home; `/` alone fails. Whole reads over 64 MiB fail (read a range).
- `worker/ocworker.c`: `ocworker BASE JOIN|@FILE|- IDFILE [HOME=dir] [SECS=n] [ONCE]`; handshake, welcome, hello (`os` "aros" on AROS), file calls, replies split into 65,518-byte pieces, incoming pieces joined up to 160 MiB; `start`/`attach`/`kill` answered `failed`, `stdin` `ok: false`, peer requests `ok: false`; reconnects after 3 s with the paired identity.
- `tests/unit/test_mfs.c`: 39 checks (mapping, base64, every call, errors). `tests/live/test_worker.sh`: join, online, reconnect against a throwaway server. `tests/live/machine_drive.py`: a model reads and writes a machine's files through its tools.
- `parity/deviations/AR08-machine-worker.md`.

## Bugs found

- Join decode overflow: 43 base64url characters decode to 33 bytes with the padding byte, and the decoder wrote them into 32-byte key buffers. On the host it was harmless; on AROS the extra zero byte landed in the worker's identity, so the home refused the handshake ("link: not welcomed (-3)" 31 times in one run). The Phase 0 spike `spikes/s06-noise/oclink.c` has the same pattern but its stack layout hid it. Fix: decode into 36-byte buffers and copy 32.
- Link drops every ping interval on AROS: `link: closed by the home (-1: Server returned nothing (no headers, no data))` several times in 120 s. Fix: the worker answers each WebSocket ping with a pong itself and pings the home after 20 s without a message; afterwards one link held 120 s and 250 s.
- On the rtl8139 NIC (10.0.2.2) the join never got a welcome; on the e1000 NIC (10.0.3.2) it did (Phase 0 noted the link is slow on rtl8139/slirp). The first try spent that join string.

## Results

- Host: `PASS mfs: 39 checks, 0 failure(s)`; `PASS worker-live: 5 checks, 0 failure(s)`; the full `make test` passes.
- `make aros`, `make aros-dell`: `PASS gates: 20 file(s), r12=0, libpthread absent`.
- Host worker, model `nvidia/minimaxai/minimax-m3.1-flash`: tools `read:completed write:completed`, reply "from the worker", the file on disk "written by the model".
- QEMU (`test_mfs /RAM/mfstest`): `PASS mfs: 39 checks, 0 failure(s)`. Worker on e1000: machine status `"os":"aros"`; tools `read:completed write:completed`, reply "from the AROS worker"; `type RAM:mw/home/sub/new.txt` printed "written by the model". With the keepalive: `PASS worker: machine qemu, 1 link(s), 0 file calls, 0 refused, 1 messages in 1 frames sent` over 120 s; a 156000-byte file read by the model in parts: `PASS worker: machine qemu, 1 link(s), 29 file calls, 0 refused, 30 messages in 45 frames sent` over 250 s.
- Dell: `PASS mfs: 39 checks, 0 failure(s)`; join `welcomed as "dell" (join)`; tools `read:completed write:completed`, reply "from the Dell worker"; `PASS worker: machine dell, 1 link(s), 25 file calls, 0 refused, 26 messages in 29 frames sent`; `type RAM:mw/home/sub/new.txt` printed "written by the model".
- Not yet proven live: a message from the home in more than one piece (a write over 65,518 bytes).
