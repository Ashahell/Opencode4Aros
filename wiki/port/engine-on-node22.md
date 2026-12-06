# The OpenCode Engine on Node 22 (E0)

> Sources: project work log, 2026-12-06
> Raw: [E0: upstream's Node bundle on Node 22.23.1](../../raw/port/2026-12-06-e0-node22-feasibility.md); [Phase 7 slice 6 soak](../../raw/port/2026-12-06-phase7-soak.md)
> Updated: 2026-12-06

## Overview

Phase E0 of [PLAN-ENGINE-ON-AROS.md](../../PLAN-ENGINE-ON-AROS.md) ran upstream's Node edition of the engine (v2.4.5, `build-node.ts --bundle-only`) on Linux with Node 22.23.1, the version Terminills' `aros-web` brings to AROS. With a one-function preload shim (`Promise.try`) it passes the project's live tests, a 1 h drive.py run and 200 model turns. Only two natives are needed for `opencode serve`: node-pty (the terminal) and ripgrep (file search). Its memory peaks at about 490 MB during start, well under the Dell's free memory. Gate GE0 passes; `--jitless` is not an option, because the bundle needs WebAssembly at start.

## Node version

- Upstream pins Node 26.4.0 and passes `--experimental-ffi`, which Node 22 rejects; the flag is dropped.
- Node 22.23.1 lacks `Promise.try`, `RegExp.escape`, the `Uint8Array` base64/hex methods, `Math.sumPrecise` and `node:ffi`. All are guarded or sit in the code-mode sandbox's intrinsics, except `Promise.try` in the MCP socket transport's `send`.
- Without a shim, a client-MCP attach (the route aros-mcp's `mcpattach` uses) fails with `close 1011 attach failed`; with a 5-line `--import` preload defining `Promise.try`, initialize and `tools/list` go through.
- `node:sqlite`, global `WebSocket`, `fs.globSync` and zstd are present on 22.

## Minimal native set

| Native | Needed for `serve`? | Without it |
|---|---|---|
| node-pty (`pty.node`) | loaded at start | server does not start; a JS stub that throws on `spawn` keeps it up and only `pty.create` fails (status 500) |
| ripgrep | `/api/fs/find` | `UnknownError` on find; list, read and vcs still work |
| fff + ffi-rs | no | `fs.find` does not use them |
| @parcel/watcher, opencode-pty, libopentui | no | no test notices |
| photon, tree-sitter (WebAssembly) | yes (photon loads at start) | portable; needs a WebAssembly-capable V8 |

With node-pty and nothing else native, `make test-live` passes (core 9, app 131, drive.py, oclive with ws 8/8, the late/lost check).

## Memory and start

- Resident memory is about 470 MB right after start, with a high-water mark of about 490 MB, whatever `--max-old-space-size` (256 or 512) says; the cap lowers the start figure but not the peak.
- After 5 min of drive.py it is 318 to 345 MB; after 1 h (5382 operations, 0 errors) 184 MB.
- 200 model turns in one session (Nvidia `minimax-m3.1-flash`, 20 with a tool call): all pass, about 25 s per turn, resident memory between 246 and 352 MB and no growth.
- 11 threads in every run, `--single-threaded` included. Start, first answer and stop take 1161 ms (777 ms with `--single-threaded`).
- The Dell had `3832547952` bytes free when idle after the 24 h soak, more than seven times the 1 h run's high-water mark (`VmHWM: 498684` kB).
- `--jitless` fails at start (`WebAssembly is not defined`), so a weak AROS CPU cannot be modelled that way, and an AROS V8 needs its JIT or a WebAssembly interpreter.

## Gate GE0

Passed on Linux: the bundle serves the project's tests on Node 22.23.1 with a small preload shim, inside the Dell's memory. Next is E1 (Node on AROS, UP, QEMU). Still open from E0: `oclive` from the QEMU lane against the Node 22 server, and a speed model of the Dell's CPU.

## See Also

- [Porting Strategy](porting-strategy.md)
- [Risks and Open Questions](risks-and-open-questions.md)
- [aros-mcp: MCP on AROS](../aros/aros-mcp.md)
- [Phase 7 Hardening](phase7-hardening.md)
