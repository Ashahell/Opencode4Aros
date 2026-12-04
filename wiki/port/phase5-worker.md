# Phase 5 Machine Worker

> Sources: project work log, 2026-12-04
> Raw: [Phase 5 worker log](../../raw/port/2026-12-04-phase5-worker-log.md)
> Updated: 2026-12-04

## Summary

Phase 5 turns an AROS machine into an OpenCode "machine": the engine runs on a host server, and the agent's tools read and write files on the AROS disk. Slice 1 is done: `ocworker` dials the server's machine link, joins with a join string, sends a protocol-3 hello and serves every file call. On the host, on QEMU and on the Dell a model read a file from the worker's disk and wrote a new one there through its own tools. Processes and peer links are refused for now (deviation AR08).

## How it fits together

- The server must run with `OPENCODE_FLAGS=machines`. `POST /api/experimental/machine {name, reach}` makes a join string; it expires after about 5 minutes and is spent on the first try, whatever happens next.
- `ocworker BASE JOIN|@FILE|- IDFILE [HOME=dir] [SECS=n] [ONCE]` keeps its Ed25519 seed in IDFILE and the pinned home key in IDFILE.home; later runs reconnect with `-`.
- The agent reaches a machine's files with paths like `aros:/RAM/mw/home/hello.txt` in its tools. The server's file routes take only local locations, so a machine folder cannot be opened as a location.
- `ocore/src/oc_mfs.c` holds the file calls with the semantics of upstream's local environment (write makes parents, remove is recursive and quiet, stat does not follow a final symlink). The home sends POSIX paths: `/VOL/a/b` becomes `VOL:a/b`; `/` alone has no AROS name.

## Lessons

- A join decode wrote 33 bytes into 32-byte key buffers; on AROS the extra byte corrupted the worker's identity and the home refused every handshake without saying why. The Phase 0 spike has the same pattern, hidden by its stack layout.
- The home pings every 30 seconds and drops a link it has not heard from for a whole interval. On AROS links dropped that way until the worker answered pings itself; it now also pings after 20 seconds of quiet.
- On QEMU the link works over the e1000 NIC (10.0.3.2); over rtl8139 the join never got its welcome.

## Results

| Lane | Result |
|---|---|
| Host | `PASS mfs: 39 checks`; `PASS worker-live: 5 checks`; model run: `read:completed write:completed` |
| QEMU | `PASS mfs: 39 checks`; model run: reply "from the AROS worker", the new file printed "written by the model"; a 156000-byte file read in parts: `29 file calls`, `30 messages in 45 frames sent`, one link for 250 s |
| Dell | `PASS mfs: 39 checks`; model run: reply "from the Dell worker", `25 file calls`, `26 messages in 29 frames sent`, the new file printed "written by the model" |
| Gates | `PASS gates: 20 file(s), r12=0, libpthread absent` for both AROS builds |

Not yet proven live: a message from the home in more than one piece (a write over 65,518 bytes).

## Still to do in Phase 5

Processes (`start`, `stdin`, `attach`, `kill`, `release` through `SystemTags` and `PIPE:`, with an output replay buffer), the identity in `ENVARC:OpenCode/machine.key`, GNU tool defaults, the `S:User-Startup` autostart, and the exit run: a host session edits and builds an AROS C project on AROS.

## See Also

- [Machine Link Protocol](../opencode/machine-link-protocol.md)
- [Phase 4 Desktop Parity](phase4-parity.md)
- [Phase 0 Results](phase0-results.md)
