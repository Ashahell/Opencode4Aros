# The OpenCode Engine on AROS (E1–E6)

> Sources: project work log, 2026-12-09; terminills `chromium-156-aros-cef` branch (aros-web + chromium-aros-patches); Vulkan4Aros llm-wiki `aros-smp.md`, `aros-v1-elf-loader-large-modules.md`; upstream v2.4.5 `build-node.ts`, `target.ts`
> Raw: [E1 inputs](../../raw/port/2026-12-09-e1-inputs.md); [E1 Chromium checkout prep](../../raw/port/2026-12-09-e1-chromium-checkout.md); [Terminills aros-web (156 branch)](../../raw/aros/2026-12-06-terminills-aros-web-node.md); [engine-on-AROS inputs](../../raw/port/2026-12-06-engine-on-aros-inputs.md)
> Updated: 2026-12-09

> **Status: Outdated** (2026-12-09)
> E1–E6 (run the OpenCode engine on AROS via Node/V8/Chromium) was explored and NOT pursued.
> Licensing on `aros-web`/`chromium-aros-patches` is unresolved, the Chromium checkout is tens of GB,
> Node integration with the Chromium 156 engine is unvalidated, and memory concerns exist on AROS
> hardware. The shipping design is the all-C client: `opencode serve` runs on a host; AROS gets a
> native Zune desktop client (`ocore-c`) plus `ocworker` machine worker and `OCUpdate` updater.
> See [OpenCode for AROS — Architecture (final)](architecture-final.md).

## Overview

Phase E1 of [PLAN-ENGINE-ON-AROS.md](../../PLAN-ENGINE-ON-AROS.md) runs the OpenCode engine on Node for AROS, single-process (UP), on QEMU. E0 (Linux, Node 22.23.1) passed: the v2.4.5 bundle serves the project's tests with a one-function `Promise.try` preload shim, needs only node-pty and ripgrep as natives, peaks at ~490 MB at start, and `--jitless` is not an option because WebAssembly loads at start. E1 is the port of that runtime to AROS itself.

## Licence (E1 step 1) — unblocked

Terminills confirmed (2026-12-09, 3:16 PM) that the `chromium-156-aros-cef` branch defaults to **APL** (AROS Public License) unless updated. No `LICENSE` file is present on either repo on that branch; the README states licensing "follows each source file and imported project's notices." Local experiments are permitted; a contrib recipe / redistribution still benefits from an explicit statement.

## Repositories and pins (E1 steps 2–3)

| Repo | Branch | Pin / commit |
|---|---|---|
| terminills/aros-web | `chromium-156-aros-cef` | Node 22.23.1; source `dd40e6db...` |
| terminills/chromium-aros-patches | `chromium-156-aros-cef` | `upgrade/156/snapshot` queue |
| Chromium src | — | `2ad9b7f5a86846e0b264090723a6a78964bb84c4` (156.0.8078.96 / CEF 8078) |
| v8 | — | `6500240d220d9eaba51ea0012f60e926fe4b6472` |
| CEF | — | `6028375a4532fb89d23b58635f5c0d3a82c93959` |
| third_party/angle | — | `f10470c77e4810ece55cbe8e08469a31610e92f4` |
| depot_tools | — | `132599ebbd8d22d1b1bd5ea703a6d3bc493edd71` |
| Bundled Rust | — | `1edd55dcfcd573872c727fa3e086369a71661ee0` (1.100.0) |
| ADT AROS base | — | `10ff84d8` ("AROS master baseline") |

The 156 branch is a whole updated architecture — Chromium 124 → 156, GCC 16.2.0 + Binutils 2.47 toolchain, shared `v8.library`, native Rust std glue. Node/Electron integration with the 156 engine is **not yet validated**. The root (Chromium 124) baseline remains the retained, validated one; consider starting E1 from Chromium 124 if 156 proves unstable.

## SDK provisioning (in progress)

- AROS tree cloned at `10ff84d8` into `/home/miller/Work/projects/Vulkan4Aros/src/abi/v1/AROS`
- ABI stamp: `-1` (WIP development value at this commit) → `src/abi/v1/ABI`
- Local provisioning script: `ci/aros_abi_provision_local.sh` (adapted from Vulkan4Aros `scripts/aros_abi_provision.sh`; hardcodes the writable project path)
- `configure --target=pc-x86_64` completed (meson missing → Meson components skipped, non-fatal)
- `make -j$(nproc)` building the pc-x86_64 SDK in background
- Next: `ci/sdk-freeze.sh` → `build/sdk`; `ci/sdk-freeze-dell.sh` → `build/sdk-dell` (Dell twin)

## E1 step 2 — struct Task / ABI match: key finding

At AROS master `10ff84d8` (`compiler/include/exec/tasks.h`):

```c
struct Task
{
    ...
    struct List     tc_MemEntry;
    APTR            tc_UserData;
#if defined(__AROSPLATFORM_SMP__)
#if defined(__AROSEXEC_SMP__)
    spinlock_t      tc_SpinLock;   /* SMP per-task lock */
#else
    spinlock_t      tc_Pad;        /* same size, non-SMP */
#endif
#endif
};
```

- `tc_SpinLock` exists only when both `__AROSPLATFORM_SMP__` and `__AROSEXEC_SMP__`
- Otherwise `tc_Pad` (same `spinlock_t` size → struct size identical, field name differs)
- This mirrors the Phase 2 Dell crash: QEMU lane SDK had `tc_SpinLock`, Dell SMP kernel did not; every `struct Process` field after `pr_Task` was 128 bytes off
- Action: confirm which SDK the QEMU lane and Dell use, and match aros-web's Node build against the correct one; audit `mov %rax,%r12` (r12 base-register ABI) per gate

## E1 step 4 gates — ready

- `ci/aros-gates.sh`: r12 audit (`mov %rax,%r12` must be 0) + no `__pthread_Init_Func`
- `ci/aros_arch_gate.py` (new): AROS v1 ELF loader gate — ET_REL only, x86-64, OS/ABI = AROS (0x0f), ABI version 11, relocation types allowed by `relocate()` (rejects PIC GOT* → require `-fno-pic -fno-pie`), no undefined non-weak symbols, no COMMON symbols, `.got` section when GOTOFF64 relocations present, `.symtab`+`.strtab` present (never strip beyond `--strip-debug`)
- Tested PASS against `curl_aros.x86_64` (ELF64 REL, AROS, R_X86_64_64 + R_X86_64_PC32 only)

## E1 step 5 QEMU smoke — depends on SDK + Chromium build

- `node -e`, then aros-web's `node-net-smoke`, `node-spawn-smoke`, `node-tty-smoke`
- Requires a built `workbench-libs-node` binary

## Upstream engine constraints (from E0)

- Node edition pins NODE_VERSION = "26.4.0"; aros-web brings Node 22.23.1
- No mmap on AROS; V8 code range + heap from aros-web's allocator patches
- SQLite: POSIX record locks fail on the AROS SDK → Exec semaphores + DOS `SameLock` identity in a versioned registry (per the 156 branch's native SQLite work)
- E0 measured ~490 MB peak at start on Node 22; Dell idle free = ~3.8 GB, more than 7x the peak
- A stricter V8 156 multi-app test failed: two extra isolates in app B reduced guest free RAM by ~1.55 GiB — memory budget is a live risk

## E2–E6 (not started)

- **E2:** Node conformance on AROS (UP) — fs/net/http/tls/child_process/stream/sqlite tests; journal_mode=DELETE for SQLite (no mmap/WAL)
- **E3:** Native dependencies — node-pty on Console NG, ripgrep from contrib Rust crosstool, pdksh as ksh shell, git from contrib
- **E4:** Engine on AROS UP — `node opencode.mjs serve` on QEMU, desktop app connects over forwarded port, 24 h soak
- **E5:** SMP — audit against Vulkan4Aros `aros-smp.md`, test `-smp 1/4/16`, fallbacks `--single-threaded` / pin to one core
- **E6:** Shipping and updates — per-upstream-release LHA packs, signed feed, desktop "Local engine" mode

## Open items

- Chromium checkout is tens of GB; needs depot_tools + the `upgrade/156/snapshot` queue; downloads need owner's yes
- SDK build time: tens of minutes (background)
- Node on the 156 engine unvalidated; Chromium 124 baseline is the fallback
- Exact ADT AROS base commit for aros-web's Node build not recorded beyond `10ff84d8`

## See Also

- [Porting Strategy](porting-strategy.md)
- [Risks and Open Questions](risks-and-open-questions.md)
- [The OpenCode Engine on Node 22 (E0)](engine-on-node22.md)
- [aros-mcp: MCP on AROS](../aros/aros-mcp.md)
- Full plan: [PLAN-ENGINE-ON-AROS.md](../../PLAN-ENGINE-ON-AROS.md)
