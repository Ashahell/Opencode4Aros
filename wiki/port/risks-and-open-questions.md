# Risks and Open Questions

> Sources: project work log, 2026-12-02; [AROS Rust toolchain](../aros/aros-rust-toolchain.md); [Machine link](../opencode/machine-link-protocol.md); [AROS-contrib components](../aros/aros-contrib-components.md); aros-development skill notes
> Raw: [Phase 1 work log](../../raw/port/2026-12-02-phase1-log.md); [AROS-contrib survey](../../raw/aros/aros-contrib-survey.md); [machine link sources](../../raw/opencode/machine-link-protocol-sources.md); [monorepo snapshot](../../raw/opencode/monorepo-snapshot-2.4.3.md); [Phase 2 work log](../../raw/port/2026-12-02-phase2-log.md); [Phase 7 slice 5](../../raw/port/2026-12-05-phase7-fuzz-corpus-in-ci.md); [Git on AROS and Amiga](../../raw/aros/2026-12-06-git-on-aros-and-amiga.md); [Terminills aros-web](../../raw/aros/2026-12-06-terminills-aros-web-node.md); [engine-on-AROS inputs](../../raw/port/2026-12-06-engine-on-aros-inputs.md); [Git on the machines](../../raw/aros/2026-12-06-git-on-the-machines.md); [Git cross-build and tests](../../raw/aros/2026-12-06-git-cross-build-and-tests.md); [E0 on Node 22](../../raw/port/2026-12-06-e0-node22-feasibility.md); [Blood on AROS](../../raw/port/2026-12-29-blood-on-aros.md); [The Blood parser inside the app](../../raw/port/2026-12-30-blood-sse-in-the-app.md)
> Updated: 2026-12-30

## Overview

Ranked risks for the port, with the probe that retires each one early.

| # | Risk | Impact | Early probe (Phase 0) |
|---|---|---|---|
| R1 | Generator can't express all 575 schemas / 105 event variants in C | gaps in API | ocgen dry run; untyped `json_t*` fallback per op |
| R2 | curl SSE/WebSocket on AROS (no non-blocking wakeup pipe) | no live events | 10 min SSE + WS echo from hosted AROS and QEMU |
| R3 | AROSTCP non-blocking connect panic (`tcp_output`), IPv6 ND crash | VM hangs | QEMU `ipv6=off`; force blocking connect in curl (`curlx_nonblock` no-op) if it trips |
| R4 | SDK ABI mismatch (r12 vs rdx) | crashes on first LVO | audit `mov %rax,%r12` == 0 on all artifacts |
| R5 | Zune is not UTF-8 native; rich Markdown/code rendering | poor transcript | custom transcript class prototype |
| R6 | Machine link is `experimental` and may change | worker breaks | conformance tests vs upstream TS tests; fallback: host-side SSHFS/SMB share |
| R7 | ~~No git on AROS~~ Outdated 2026-12-06: contrib builds git 2.55.0 (`development/scm/git`, into `Developer:`); not installed on the QEMU image or the Dell (checked 2026-12-06: `Which git` and a disk search find nothing). Cross-built here (2026-12-06): local repositories work on both; anything that runs a git child process fails (QEMU: `can't dup helper output fd`; Dell: `git fsck` hangs in vfork), so clone and fetch do not work yet | VCS tools fail for AROS-local repos if git is missing or broken there | keep the repo on the host; retry clone over HTTPS on an AROS whose posixc gives a vfork child its own descriptor table (as in the current AROS source) |
| R8 | Process model (no fork, no PTY) | `shell` tool semantics differ | `SystemTags` + PIPE:, document deviations |
| R9 | Memory fragmentation / no `avail flush` | long sessions degrade | bounded caches, soak tests |
| R10 | Upstream API churn (`experimental` = 43 operations) | frequent breaks | only bind stable groups first; gate experimental behind flags |
| R12 | Dell: processes started by `Run` get no CLI, so the C startup takes the Workbench path and crashes before main | no `Run` or detached launch on that kickstart | cause measured in [Phase 1 Foundations](phase1-foundations.md); start directly, create tasks in code; AROS dos/shell fix |
| R13 | AROSTCP offers TCP window scaling with its 128 KiB default buffer; with a peer that refuses it (QEMU SLIRP) it advertises a wrong window and sends no window update, so responses stall ~5 s | slow responses, event stream reconnect loop | measured in [Phase 2 Core](phase2-core.md); oc_net sets SO_RCVBUF 32768 on AROS; AROSTCP fix upstream |
| R14 | e1000.device 1.2 (09/15/26) on the QEMU image allocates a Tx buffer per frame in a soft interrupt and frees it in the hardware interrupt; the free races task allocations and corrupts the TLSF lists | system halt after 5-10 minutes of load | **Fixed on the QEMU lane** with the preallocated-Tx build (upstream PR #2378): 1 h e1000 soak, 674 checks, 0 failed ([Phase 2 Core](phase2-core.md)). The Dell's driver 1.3 already has the fix; the Dell crash was R15 |
| R15 | Our ABI v1 SDK has `tc_SpinLock` at the end of `struct Task`; the Dell's SMP master kernel does not (upstream `21200a1a87`). Every `struct Process` field after `pr_Task` is 128 bytes off, including in the SDK's C startup | crash at start (PutMsg/GetMsg on a NULL list), seen as an empty Software Failure requester | Fixed: `oc_sys.c` uses no `struct Process` field; Dell binaries are built against `build/sdk-dell` (`make aros-dell`). QEMU-image binaries keep the v1 SDK. Verified on the real Dell: 600 s with load, 112 checks, 0 failed. Two layouts until the QEMU image moves past `21200a1a87` |

## Open questions

- Is upstream's Rust `opencode-worker` source public? Only as a behavioural reference — the AROS worker is C.
- Which machine-link endpoints are mandatory for tool execution vs optional peers?
- Target AROS flavours: **x86_64 ABIv1 only (decided 2026-12-22; ABIv11 is no longer a target)**; all-C keeps i386/m68k/PPC possible later.
- Memory-safety in C JSON/network code: fuzz `oc_sse`, `oc_noise` frames and generated decoders on Linux (libFuzzer/ASan) in CI. Done in Phase 7 slice 5: ten targets, committed corpus replayed in `make test`, fuzzing in `ci/upstream.sh` (see [Phase 7 Hardening](phase7-hardening.md)). A memory-safe module written in Blood and called from C is possible since 2026-12-28; the event-stream parser works that way in a test build of the app, in QEMU only: [Blood on AROS](blood-on-aros.md).
- Host default: local Linux in a VM, LAN server, or OpenCode cloud via `/pair`?
- Can the engine run on AROS itself? Terminills' `aros-web` brings Node 22.23.1 (libuv, npm) to ADT AROS as source, validated in QEMU. Unchecked: whether the OpenCode server runs on plain Node (upstream lists `@effect/platform-node` and `@effect/sql-sqlite-node` next to Bun), node-pty and native SQLite on AROS, memory on the Dell, and whether it builds for our AROS images. Upstream's Node edition pins `NODE_VERSION = "26.4.0"` and bundles the engine (TypeScript, Effect) into one `dist-node/opencode.mjs` with Vite, so only the runtime and the natives (node-pty, @parcel/watcher, fff, ripgrep, photon WebAssembly, iroh) need porting. Plan: [PLAN-ENGINE-ON-AROS.md](../../PLAN-ENGINE-ON-AROS.md), phases E0 (Linux feasibility on Node 22.23.1) to E6, UP and SMP kept apart. E0 (2026-12-06, Linux): the v2.4.5 bundle runs on Node 22.23.1 with a `Promise.try` preload shim; only node-pty and ripgrep are needed for `serve`; memory peaks near 490 MB at start; `--jitless` fails (WebAssembly). See [The OpenCode Engine on Node 22](engine-on-node22.md).
