# E0: upstream's Node bundle on Node 22.23.1 (Linux)

> Source: project work log (this session)
> Collected: 2026-12-06
> Published: 2026-12-06

## Build

- Upstream `upstream/` at `v2.4.5`; `packages/cli/script/build-node.ts --bundle-only` with bun 1.4.4 (mise), 53 s.
- Output `packages/cli/dist-node`: 78M in all; `opencode.mjs` 15831014 bytes; `assets/app-archive.bin` 26M.
- `build-node.ts` pins `NODE_VERSION = "26.4.0"`; the bundle's Node arguments are `--experimental-ffi --use-system-ca --disable-warning=ExperimentalWarning`. Node 22 rejects `--experimental-ffi` as a bad option; the test wrapper drops it.
- Node 22.23.1 from mise. Wrapper `bin/opencode` (scratch): `node --use-system-ca --disable-warning=ExperimentalWarning --import node22-shim.mjs opencode.mjs "$@"`.

## Node APIs newer than 22

- Checked on Node 22.23.1 (and v26.14.0 for comparison). Missing on 22: `Promise.try`, `RegExp.escape`, `Uint8Array.fromBase64`, `Uint8Array.prototype.toBase64`, `Uint8Array.fromHex`, `Math.sumPrecise` (also missing on 26.14.0), `node:ffi` (`ERR_UNKNOWN_BUILTIN_MODULE`). Present on 22: `Iterator.from`, `Array.fromAsync`, `Set.prototype.union`, `Symbol.dispose`, `process.getBuiltinModule`, `module.registerHooks`, `fs.globSync`, `zlib.zstdCompress`, `URL.parse`, global `WebSocket`, `navigator`, `CompressionStream`, `node:sqlite`.
- Where the bundle uses the missing ones:
  - `RegExp.escape`, `Math.sumPrecise`, `Uint8Array.fromBase64`/`toBase64` (the `["fromBase64",1,...]` entries): intrinsics of the code-mode sandbox interpreter; only reached when model-written code calls them.
  - `encodeBytes` checks `typeof fr=="function"` before `Uint8Array.prototype.toBase64` and falls back.
  - `node:ffi`: inside `try{const cr=requireModule("node:ffi");...}catch(`; the opentui path says "bun-ffi-structs pointer operations require Bun or Node.js 26.1+ with node:ffi enabled (--experimental-ffi)." (TUI only).
  - `Promise.try` unguarded in the MCP socket transport: `send:kr=>fr!=="open"?Promise.reject(new Error("Not connected")):Promise.try(()=>{cr.send(...)})`.
- Shim `node22-shim.mjs` (preload with `--import`): defines `Promise.try` only, 5 lines.
- Client-MCP check (`/api/experimental/client-mcp?name=e0`, a small MCP server written for Node 22's global WebSocket):
  - With the shim: `seen: initialize,notifications/initialized,tools/list`.
  - Without the shim: `close 1011 attach failed`, no message seen. This is the route aros-mcp's `mcpattach` uses.

## Tests on Node 22.23.1, full bundle

- `make test-live`: `PASS core: 9 checks`, `PASS app: 131 checks`, `PASS oclive`, `PASS oclive late/lost`.
- `tests/live/test_worker.sh` with `OPENCODE_FLAGS=machines`: 8 checks pass.
- Fixture recording (`make record` route set) against Bun and Node 22 servers: 58 interactions each, same routes and shapes; `/api/vcs` is empty on the first call on both.

## Natives stripped

- Removed from a copy of `dist-node/assets`: `libfff_c.so`, `pty.node`, `opencode-pty`, `libopentui.so`, `watcher.node`, `ripgrep/rg`, `ffi-rs.linux-x64-gnu.node`.
- Without `pty.node` the server does not start: `Error: Failed to load native module: pty.node, checked: build/Release, build/Debug, prebuilds/linux-x64`. The bundle loads node-pty at start (`process.env.OPENCODE_NODE_PTY_PATH=...`); the other natives are only paths in environment variables.
- With `pty.node` back, everything else removed: `make test-live`: `PASS core: 9 checks, 0 failure(s)`, `PASS app: 131 checks, 0 failure(s)`, `drive: 9 bursts, 48 operations, 0 errors`, `PASS oclive: 8 checks, 0 failed, stream connected, ws 8/8`, `PASS oclive late/lost`.
- node-pty replaced by a JavaScript stub whose `spawn` throws: the server starts; `PASS core: 9 checks`, `PASS app: 131 checks`; `FAIL ws: pty.create err=0 status=500`, `FAIL oclive: 8 checks, 0 failed, stream connected, ws 0/0`. Only the terminal is lost.
- File routes with `/usr/bin/rg` hidden (bind-mounted `/dev/null` in a user namespace):
  - no `rg`, no fff: `/api/fs/find` returns `{"_tag":"UnknownError","message":"Server failed to handle the request. ..."}`; `/api/fs/list`, `/api/fs/read/*` and `/api/vcs/status` work.
  - bundled `rg` only: `/api/fs/find` works.
  - fff + ffi-rs only, no `rg`: `/api/fs/find` still fails. fff is not what `fs.find` uses.
- `@parcel/watcher`, `opencode-pty`, `libopentui.so`, fff and ffi-rs: no project test needs them for `serve`.
- Minimal native set for `opencode serve`: node-pty (terminal; a stub keeps the server up without it) and ripgrep (file search). WebAssembly stays (photon, tree-sitter).

## Memory and start (minimal native set, drive.py, Linux x86-64)

- `--jitless`: the server does not start: `Warning: disabling flag --expose_wasm due to conflicting flags`, then `ReferenceError: WebAssembly is not defined` at `requirePhoton_rs`.
- Start, `with-server.sh true` (start, first answer, stop): default 1161 ms, `--single-threaded` 777 ms.
- 300 s of drive.py per variant (`drive: 74 bursts, 438 operations, 0 errors` each), kB from `/proc/PID/status`:

| Variant | VmRSS at start | VmHWM | VmRSS after | Threads |
|---|---|---|---|---|
| default | 472464 | 492348 | 344448 | 11 |
| `--max-old-space-size=256` | 404800 | 493648 | 340080 | 11 |
| `--max-old-space-size=512` | 456860 | 486704 | 340736 | 11 |
| `--single-threaded` | 466060 | 497548 | 317924 | 11 |

- 1 h drive.py: `drive: 898 bursts, 5382 operations, 0 errors`; start `VmHWM: 498684 VmRSS: 479896 Threads: 11`, after `VmHWM: 498684 VmRSS: 184028 Threads: 11`.
- 200 model turns, one session, `nvidia/minimaxai/minimax-m3.1-flash`; every tenth turn asks for the read tool on `hello.txt`:
  - `turns: 200, ok 200, failed 0, tool turns 20, 4930 s`.
  - VmRSS every 20 turns: 352, 308, 319, 249, 246, 275, 295, 299, 313, 324 MB; start 328 MB; VmHWM 484 MB throughout; threads 11; mean 24.6 s/turn at the end.
- The high-water mark (about 490 MB) is reached during start, whatever `--max-old-space-size` is; later use stays below it.
- Dell free memory, idle, after the slice 6 soak: `Avail TOTAL` `3832547952` bytes (raw/port/2026-12-06-phase7-soak.md).

## Not done

- `oclive` from the QEMU lane against the Node 22 server (host `oclive` only).
- `make test` (offline unit tests; no server involved).
- A Linux model of a 2011 CPU; `--jitless` is ruled out by WebAssembly.
