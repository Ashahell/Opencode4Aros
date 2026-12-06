# Plan: the OpenCode engine on AROS (uniprocessor and SMP)

Status: E0 done and GE0 passed on Linux (2026-12-06); E1 next. Inputs: `raw/port/2026-12-06-engine-on-aros-inputs.md`,
`raw/aros/2026-12-06-terminills-aros-web-node.md`, the Vulkan4Aros wiki (`aros-smp.md`,
`aros-v1-elf-loader-large-modules.md`, `aros-elf-plt32-loadseg-blocker.md`), and this project's wiki.

## 1. Goal and principle

Run upstream's own engine (`opencode serve`) on AROS, so one AROS machine works with no host. The desktop app,
`ocore-c` and the worker stay as they are; the app talks to `127.0.0.1`.

**TypeScript and Effect are not ported.** They are compile-time input and plain JavaScript. Upstream already builds a
Node edition: `packages/cli/script/build-node.ts --bundle-only` bundles the whole engine (TypeScript, Effect, the AI
SDK, MCP, Drizzle, ...) with Vite into one `dist-node/opencode.mjs`. That stays a host build step, once per upstream
release, as `ocgen` is today. What is ported is what the bundle runs on:

| Layer | Port work |
|---|---|
| JavaScript runtime | Node with V8 and libuv for AROS (Terminills `aros-web`: Node 22.23.1) |
| Node built-ins the engine uses | `node:sqlite`, `node:http`, `node:child_process`, `node:fs`, `node:crypto`/TLS, `node:worker_threads`, `node:sea` |
| Native add-ons and helper programs | node-pty, @parcel/watcher, fff + ffi-rs, ripgrep, photon (WebAssembly), iroh, opencode-pty |
| Programs the agent calls | a POSIX-like shell, git, the tools in the user's project |

Two targets, kept apart throughout:

| | UP (one core) | SMP |
|---|---|---|
| Machines | QEMU lane image (ABI v1) | Dell E6320 (ABI v1 SMP, `tc_SpinLock` layout, `make aros-dell`); later QEMU `-smp N` on a tree past `21200a1a87` |
| SDK | `build/sdk` (v1) | `build/sdk-dell`; a third layout for trees past `21200a1a87`. Never mix (see memory: two struct layouts) |
| What differs | none of the threads run in parallel | `Forbid()`/`Disable()` are per core; task affinity is inherited, not "any"; real data races |

## 2. Phases and gates

### E0: feasibility on Linux (no AROS)

1. Build the Node bundle of the pinned upstream (`upstream/`, v2.4.5) with `build-node.ts --bundle-only`.
2. Run it on stock Linux **Node 22.23.1** (the `aros-web` version). Upstream pins **Node 26.4.0** for its single
   executables and passes `--experimental-ffi`; record every API the bundle needs from Node 23-26 and whether a shim
   (polyfill in a preload module) covers it. `@effect/sql-sqlite-node` needs Node 22.16 or newer (to verify).
3. Strip the natives one by one (no node-pty, watcher, fff, ripgrep download, photon, iroh, opencode-pty) and run the
   project's host tests against that server: `make test`, `tests/live/drive.py`, the golden transcripts, `oclive` from
   the QEMU lane. This gives the **minimal native set**.
4. Measure the budget: resident memory after start, after 200 turns, after a 1 h `drive.py` run; start time; with
   `--max-old-space-size` at 256/512 MB; with `--single-threaded` and `--jitless` to model a weak AROS machine.

**Gate GE0:** the bundle serves the project's tests on Node 22.23.1 with at most a small preload shim, inside a memory
budget the Dell has (free memory measured on the Dell, not assumed). If it needs Node 26, stop and decide between
porting a newer Node (V8 no longer shared with Chromium 124) and patching upstream.

**E0 result (2026-12-06), GE0 passed.** Record: `raw/port/2026-12-06-e0-node22-feasibility.md`; wiki
`wiki/port/engine-on-node22.md`.
- Node 22.23.1 runs the v2.4.5 bundle without `--experimental-ffi`. The only unguarded newer API is `Promise.try` in the
  MCP socket transport; a 5-line `--import` preload adds it (without it a client-MCP attach closes with 1011).
- Minimal native set for `serve`: node-pty (loaded at start; a JS stub keeps the server up with the terminal off) and
  ripgrep (`/api/fs/find`). Not needed: @parcel/watcher, fff + ffi-rs, opencode-pty, libopentui. WebAssembly is needed
  at start (photon), so `--jitless` does not run and the AROS V8 must keep WebAssembly.
- With node-pty only: `make test-live` passes (core 9, app 131, drive.py, oclive ws 8/8, late/lost).
- Memory: about 490 MB high-water mark at start whatever `--max-old-space-size` says; 184 MB after 1 h of drive.py
  (5382 operations, 0 errors); 246-352 MB over 200 model turns (all passed), no growth. The Dell had 3832547952 bytes
  free when idle. 11 threads even with `--single-threaded`.
- Not done: `oclive` from the QEMU lane against the Node 22 server; a speed model of the Dell's CPU.

### E1: Node on AROS, UP, QEMU

1. Licence: `aros-web` and `chromium-aros-patches` have no licence file. Local experiments only until the owner
   states one; ask before any redistribution or contrib recipe.
2. Find `aros-web`'s base: the ADT AROS commit it builds against, its `struct Task` layout (`tc_SpinLock` or not), its
   SDK ABI (`mov %rax,%r12` count must be 0). Match it to one of our images or rebuild an image.
3. Build in a new, dedicated lane (no other project's lane or tree): an ADT tree with `external/aros-web`, a Chromium
   124.0.6367.0 checkout with `chromium-aros-patches/apply.sh`, target `workbench-libs-node`. Check disk first
   (a Chromium checkout is tens of GB). Downloads need the owner's yes.
4. Gates on every artifact: Vulkan4Aros `scripts/aros_arch_gate.py` loader rules (ET_REL only, relocation types in
   `relocate()`, no undefined non-weak symbol, no COMMON, a `.got` for GOTOFF64, a `.symtab`; build `-fno-pic`, never
   strip beyond `--strip-debug`), and this project's r12 audit. Large binaries are the known risk: the v1 loader
   refused 12,811-section and larger ET_REL files.
5. Smoke on QEMU: `node -e`, then `aros-web`'s own `node-net-smoke`, `node-spawn-smoke`, `node-tty-smoke`.

**Gate GE1:** `node` starts, runs its smokes, and exits clean under Mungwall-free and Mungwall runs (slice 4 method).

### E2: Node conformance on AROS (UP)

1. Run Node's own tests for the modules the engine uses (`test/parallel`: fs, net, http, https/tls, child_process,
   stream, crypto, zlib, sqlite, worker_threads, timers) on QEMU; triage into fix, shim, or deviation note.
2. AROS rules to apply (from this project's records):
   - paths: `/VOL/a` ↔ `VOL:a` as in `oc_mfs`; `/` alone has no AROS name (AR08);
   - processes: `SystemTags()`, merged stdout/stderr, Ctrl-C for every signal (AR08); processes started by `Run` on
     the Dell get no CLI (R12), so use `CreateNewProc` with `NP_Cli` (as `ocspawn`);
   - network: AROSTCP blocking-connect panic (R3), IPv6 off, `SO_RCVBUF` 32768 (R13), `WaitSelect` with an exec
     signal for wakeups; e1000 Tx fix on the QEMU image (R14);
   - TLS: the engine passes `--use-system-ca`; ship a CA bundle and point Node at it;
   - memory: no `mmap`; V8 code range and heap from `aros-web`'s allocator patches; no `avail flush` on the Dell.
3. SQLite inside Node: no `mmap` means no WAL shared memory. Force `journal_mode=DELETE` (or WAL with
   `locking_mode=EXCLUSIVE`) and test file locking on the AROS file system the database lives on.

**Gate GE2:** the module tests the engine depends on pass or have a written deviation; a 1 h `node` HTTP and
child-process stress on QEMU with no leak trend (`avail` sampled every minute, as in slice 6).

### E3: native dependencies

| Dependency | Used for | Plan on AROS | If it fails |
|---|---|---|---|
| `node:sqlite` (built in) | the session database | from E2 step 3 | none: required |
| `@lydell/node-pty` | PTY sessions and the terminal | AROS backend on `aros-web`'s Console NG device | no PTY: upstream already returns no `opencode-pty` for unknown platforms; PTY features off, deviation note |
| `opencode-pty` (persistent PTY helper) | PTY that outlives the engine | not ported | off |
| `@parcel/watcher` | file change events | AROS backend on DOS `StartNotify()` | watcher off; the engine rescans |
| `@ff-labs/fff-node` + `ffi-rs` | fast file finder | not ported | upstream already catches the import ("fff unavailable") |
| ripgrep (`rg`) | grep and glob tools | cross-build with the AROS Rust crosstool (contrib); install in `C:` and stop the engine downloading one | none practical: the tools need rg's output format |
| `@silvia-odwyer/photon-node` (WebAssembly) | image resizing | only if `aros-web`'s V8 has WebAssembly | images sent unresized or refused |
| `@number0/iroh` (optional) | peer links | not ported (no Iroh, as AR08) | off |
| a shell | the agent's shell tool | contrib `pdksh` as `ksh` (a shell upstream knows), or `aros-web`'s `dosbash` | AmigaShell through our worker's rules |
| git | VCS tools | contrib git 2.55.0 (`development/scm/git`) | VCS tools off |

**Gate GE3:** the minimal native set from E0 works on QEMU; each item off has a deviation note (AR09 onwards).

### E4: the engine on AROS, UP

1. Run `node opencode.mjs serve` on QEMU, started with an `ocspawn`-style launcher, password and XDG dirs on an AROS
   volume, model through the Nvidia endpoint.
2. The desktop app connects to `http://127.0.0.1:4096`. Run everything that runs against the host server today:
   `ci/aros-test.sh` (7 programs), `oclive`, `drive.py` from the host through a forwarded port, the golden
   transcripts, the permission and question flows, an edit shown as a diff and reverted, MCP with a remote server.
3. 24 h soak with the slice 6 tools (`ocrexx` prompts every 30 min, `oclive`, `drive.py`), `avail` trend recorded.

**Gate GE4:** all of it passes on QEMU UP; the soak has no failed checks and no leak beyond the machine's own drift.

### E5: SMP

1. Audit `aros-web` and our patches against the SMP rules (Vulkan4Aros `aros-smp.md`):
   - `Forbid()`/`Disable()` used as a lock between tasks: replace with `SignalSemaphore` or the `execlock` locks;
   - every task or process Node creates (V8 workers, GC and compiler threads, libuv thread pool, `worker_threads`)
     passes `TASKTAG_AFFINITY` explicitly; the default inherits the creator's core;
   - no `ThisTask`, `IDNestCnt`, `TDNestCnt` from `ExecBase`; `FindTask(NULL)` only;
   - no walking `TaskReady`/`TaskWait`; public lists only under `ObtainSystemLock()`;
   - atomics: C++ `std::atomic` and V8's are fine on x86-64; check any AROS-side "atomic" done with `Forbid()`.
2. Build for the Dell layout with `build/sdk-dell`; a separate build for any tree past `21200a1a87`.
3. Test on QEMU with `-smp 1`, `-smp 4`, `-smp 16` (few cores show ordering bugs, many show contention), then the
   Dell. Run E2's tests repeated, E4's suite, and with `UV_THREADPOOL_SIZE` = cores and 4.
4. Fallbacks if SMP is unstable: V8 `--single-threaded-gc` / `--single-threaded`; pin all Node tasks to one core with
   the affinity tag; document.
5. 24 h soak on the Dell with the engine local (app, `oclive`, prompts), as slice 6.

**Gate GE5:** E4's gate on the Dell (SMP) and on QEMU `-smp 4`; no crash in 10 repeated runs of the Node tests.

### E6: shipping and updates

1. Per upstream release: the host builds `opencode.mjs` (Vite bundle) and the release job packs it with the AROS
   `node`, the natives and `rg` into an LHA for each layout (UP, Dell SMP), signed like today's releases (Phase 6).
2. The desktop app gets a "Local engine" mode: start, stop and watch the engine, show its log; the host remains the
   default.
3. Records: deviation notes for everything turned off; a wiki article for the engine on AROS; PLAN.md phase.
4. Upstream: patches for libuv/Node/V8 go to `aros-web` (once licensed); AROS fixes (loader, SMP, AROSTCP) upstream
   as before. A contrib recipe only with a licence and the owner's OK.

## 3. Risks

| Risk | Effect | Check or mitigation |
|---|---|---|
| Node version: upstream pins 26.4.0, `aros-web` has 22.23.1 (on Chromium 124's V8) | bundle may not run | GE0 decides before any AROS work |
| `aros-web` maturity: source only, QEMU only, no full rebuild for its publication, no licence | build or legal stop | E1 steps 1-3; talk to the author early |
| Binary size vs the v1 ELF loader | "file is not executable" | `aros_arch_gate.py`; shared `v8.library` as `aros-web` does; `-fno-pic` |
| Memory on the Dell | engine plus V8 heap does not fit | GE0 budget; `--max-old-space-size`; measure free memory on the Dell first |
| Speed of a 2011 laptop CPU | slow turns | GE0 `--jitless` model; profile in E4 |
| SMP races in new code paths | random crashes | E5 audit and core-count matrix |
| Upstream churn | each release may add natives | E6 checks the asset list of `build-node.ts` per release |

## 4. Order and effort

E0 first: it is cheap (Linux only, days) and can stop the whole plan. E1-E2 are the largest (weeks to months, mostly
`aros-web` build and conformance). E3-E4 follow on UP. E5 only after GE4. E6 last.
