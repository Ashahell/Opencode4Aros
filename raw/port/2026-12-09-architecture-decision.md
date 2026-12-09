# OpenCode for AROS — final architecture decision (E1–E6 not pursued)

> Source: project work log and design decision, 2026-12-09
> Collected: 2026-12-09
> Published: Unknown

## Decision

The Chromium/Node path (plan phases E1–E6, "run the OpenCode engine on AROS itself") was
explored but will NOT be pursued. The all-C client architecture (host runs `opencode serve`;
AROS runs a native Zune desktop client + machine worker + updater) is the shipping design.

## Reasons for not pursuing E1–E6 (Chromium/Node on AROS)

- **Licensing**: `aros-web` and `chromium-aros-patches` (terminills) have no LICENSE file.
  Terminills stated the `chromium-156-aros-cef` branch defaults to APL unless updated, but no
  explicit license grant was given. Local experiments only; no redistribution or contrib recipe.
- **Chromium checkout size**: tens of GB; requires depot_tools + the `upgrade/156/snapshot` patch
  queue. Base commit `2ad9b7f5a86846e0b264090723a6a78964bb84c4` (Chromium 156 / CEF 8078).
- **Node integration unvalidated**: Node 22.23.1 integration with the Chromium 156 engine is
  "not yet validated" per aros-web README. The root (Chromium 124) baseline is the retained,
  validated one.
- **Memory concerns**: a stricter V8 156 multi-app test failed — two additional isolates in app
  B reduced guest free RAM by ~1.55 GiB. E0 measured ~490 MB peak at start on Linux Node 22;
  Dell idle free was ~3.8 GB.
- **No benefit over current design**: the all-C client already delivers the full desktop
  experience (sessions, streaming chat, tools, permissions, diffs, file browser, ARexx port,
  MCP bridge, self-update). Running the engine on AROS changes *where* it runs, not *what* it
  does.

## What was accomplished during E1 exploration

- AROS tree cloned at master `10ff84d8` into
  `/home/miller/Work/projects/Vulkan4Aros/src/abi/v1/AROS`; catalog submodules initialized.
- ABI stamped `-1` → `src/abi/v1/ABI`.
- `configure --target=pc-x86_64` completed; `make -j$(nproc)` completed successfully.
- SDK frozen via `ci/sdk-freeze.sh` → `build/sdk` (Developer + tools + toolchain).
- Cross clang verified: system `/usr/bin/clang` (23.1.5) copied to
  `build/sdk/toolchain/bin/clang`; `--target=x86_64-unknown-aros
  --sysroot=$SDK/Developer` compiles AROS object files (ELF64 REL, x86-64, exit 0).
- `ci/aros_arch_gate.py` created and tested PASS against `curl_aros.x86_64`: implements the
  AROS v1 ELF loader rules (ET_REL only, x86-64, OS/ABI = AROS 0x0f, ABI version 11, allowed
  relocation types, no undefined non-weak symbols, no COMMON symbols, `.got` when needed,
  `.symtab`+`.strtab` present).
- `ci/aros-gates.sh` (pre-existing): r12 audit (`mov %rax,%r12` must be 0) + no `__pthread_Init_Func`.
- `ci/aros_abi_provision_local.sh` created: adapted provisioning script for writable project path.

## Key ABI finding (struct Task)

At AROS master `10ff84d8` (`compiler/include/exec/tasks.h`), `struct Task` has `tc_SpinLock`
only when BOTH `__AROSPLATFORM_SMP__` and `__AROSEXEC_SMP__` are defined; otherwise `tc_Pad`
(same `spinlock_t` size, different field name). This mirrors the Phase 2 Dell crash: QEMU lane
SDK had `tc_SpinLock`, Dell SMP kernel did not.

## Shipping design (all-C client)

- **Host**: `opencode serve --service` (TypeScript/Node, upstream OpenCode 2.x)
- **AROS desktop**: native Zune/MUI client in C, connects over HTTP/SSE
- **AROS machine worker** (`ocworker`): host agent reaches AROS files/processes via Noise-encrypted link
- **AROS updater** (`OCUpdate`): signed Ed25519 update feeds from GitHub Releases
- **MCP on AROS**: CoolCat's `mcpattach`/`mcpserver` bridge via host; O8(b) bench 18/18 on QEMU lane
- **ARexx port** `OPENCODE.1`: `PROMPT`, `NEWSESSION`, `ABORT`, `OPEN`, `GETSTATUS`, `LASTREPLY`, `COPY [REPLY]`, `QUIT`

## Disk impact

The Chromium checkout at `build/e1-lane/` consumed ~135 GB and was removed after the decision.
