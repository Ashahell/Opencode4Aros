# Inputs for running the OpenCode engine on AROS

> Source: upstream checkout `upstream/` at `891bb1ba` (release: v2.4.5, 2026-12-04): `packages/{core,server,protocol,cli,util}/package.json`, `packages/cli/script/build-node.ts`, `packages/cli/src/node/target.ts`, `packages/core/src/{database/sqlite.node.ts,pty/pty.node.ts,filesystem/fff.node.ts,ripgrep/binary.ts,shell/select.ts}`; Vulkan4Aros llm-wiki `aros-smp.md`, `aros-v1-elf-loader-large-modules.md`; web search 2026-12-06: https://nodejs.org/download/release/v26.1.0/docs/api/ffi.html, https://www.mintlify.com/Effect-TS/effect-smol/installation, https://skillsmp.com/creators/effect-ts/effect, https://docs.libuv.org/en/v1.x/design.html, https://www.Github.com/libuv/libuv/blob/v1.x/SUPPORTED_PLATFORMS.md
> Collected: 2026-12-06
> Published: Unknown

## Upstream Node edition (v2.4.5)

- `build-node.ts`: `const NODE_VERSION = "26.4.0"`; bundles with Vite (`import { build } from "vite"`); `--bundle-only` writes `dist-node/opencode.mjs`; single executables via Node SEA ("Node 26.4 SEA does not support macOS x64").
- `target.ts`: platforms `darwin`, `linux`, `win32`; arch `arm64`, `x64`; otherwise "Unsupported Node executable target". Per-target assets: `@lydell/node-pty-<p>-<a>`, `@parcel/watcher-<p>-<a>` (`watcher.node`), `@ff-labs/fff-bin-<p>-<a>` (`libfff_c.so`), `@yuuang/ffi-rs-<p>-<a>` (`.node`), `opencode-pty/opencode-pty`, `ripgrep/rg`; `photonWasmAsset = "@silvia-odwyer/photon-node/photon_rs_bg.wasm"`.
- `nodeExecArgv = ["--experimental-ffi", "--use-system-ca", "--disable-warning=ExperimentalWarning"]`.
- `packages/core/package.json` maps Node variants: `sqlite.node.ts`, `pty.node.ts`, `persistent-pty/binary.node.ts`, `fff.node.ts`, `photon-wasm.node.ts`, `client-tls.node.ts`, `websocket-constructor.node.ts`.
- `sqlite.node.ts` uses `@effect/sql-sqlite-node`; comment: "node:sqlite has no error class".
- `fff.node.ts`: `await import("@ff-labs/fff-node").catch(() => ({ FileFinder: undefined }))`, "fff unavailable on node runtime".
- `pty.node.ts` loads `@lydell/node-pty` (or `OPENCODE_NODE_PTY_PATH`) and imports `isSea` from `node:sea`.
- `opencode-pty.ts`: returns `undefined` for platforms other than darwin, linux, win32 and arches other than arm64, x64.
- `ripgrep/binary.ts`: an `installed` rg is used, otherwise one is downloaded over HTTP.
- `shell/select.ts` knows `bash`, `dash`, `fish`, `ksh`, `powershell`, `pwsh`, `sh`, `zsh`.
- Dependencies of `packages/core`: `@ai-sdk/provider @effect/platform-node @effect/platform-node-shared @effect/sql-sqlite-bun @effect/sql-sqlite-node @ff-labs/fff-bun @ff-labs/fff-node @lydell/node-pty @modelcontextprotocol/client @modelcontextprotocol/core @modelcontextprotocol/server ... @parcel/watcher @silvia-odwyer/photon-node ... bun-pty diff drizzle-orm effect ... undici which zod`; optional `@number0/iroh`. `worker_threads` used in `image/photon.ts`, `image/photon-worker.ts` and the claude-agent provider.

## Web

- `node:ffi`: documented in Node 26 release docs (v26.1.0), behind `--experimental-ffi`; exact "added in" version not stated.
- Effect v4: Node.js 18 or newer in general; "`@effect/sql-sqlite-node` requires Node.js 22.16 or newer" (Effect skills page; third-party mirror). TypeScript 5.9 or higher.
- libuv: a new platform goes in `src/unix/<platform>.c` with prototypes in `src/unix/internal.h`, its own I/O polling backend (epoll, kqueue, event ports, IOCP elsewhere), and working threads for the thread pool (file system, DNS, `uv_queue_work`).

## Vulkan4Aros wiki (AROS constraints)

- SMP: `Forbid()` and `Disable()` apply to the calling core only; use `SignalSemaphore` or spinlocks; use `FindTask(NULL)`; `ThisTask`, `IDNestCnt`, `TDNestCnt` do not exist in an SMP `ExecBase`; task affinity is inherited from the parent (page says `TASKAFFINITY_ANY` is the default; source disagrees); pass `TASKTAG_AFFINITY` explicitly. Test with `-smp 4` and `-smp 16`. Commit `21200a1a87` removes `tc_SpinLock` from `struct Task`: "everything has to be rebuilt".
- v1 ELF loader: ET_REL only; a C main with whole `libLLVMSupport` (12,811 sections) gave "file is not executable"; GOT64/GOTPC64 relocations are rejected (build `-fno-pic -fno-pie`); never strip beyond `--strip-debug`. Gate: `scripts/aros_arch_gate.py`.
