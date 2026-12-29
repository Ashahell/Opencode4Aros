# Blood on AROS

> Sources: project work log, 2026-12-29
> Raw: [Blood on AROS](../../raw/port/2026-12-29-blood-on-aros.md)
> Updated: 2026-12-29

## Overview

Blood is a compiled language in early pre-alpha. A full port of this project to it was rejected: the app stays in C. Instead, a local fork of Blood 0.0.26 (`~/Work/blood-aros`, branch `aros`) gained a 64-bit ABIv1 target, so a self-contained module could one day be written in Blood and linked into the C app. That works in QEMU; no module of this project uses it yet, and nothing in the fork is committed (2026-12-29).

## Why the app stays in C

- Upstream Blood has no AROS target and takes no outside pull requests, so any AROS support is ours to maintain.
- Zune, networking, the worker and the updater are built on AROS calls, curl or OpenSSL.
- Blood's updates can break existing code, and its cryptography and TLS are unaudited.
- [The project decided on all C](porting-strategy.md) on 2026-12-02.

## What the fork can do

| Stage | State |
|---|---|
| 1. Compiler target `x86_64-unknown-aros` | done |
| 2. Core runtime: memory, exit, errors, one task | done |
| 3. Files, console, time | not started; about 250 Linux-only places in Blood's library |
| 4. Tasks and networking | not started; needs a design note first |
| 5. Zune from Blood | not planned |

Five test programs pass on ABIv1 in QEMU with 1 GB and with 6 GB of memory, including a C program that calls a Blood static library 500 times and loses 0 bytes. `aros_lint` reports 0 ERR. Nothing has run on the Dell.

## Using a Blood module from C

1. Set `AROS_SDKROOT` to the ABIv1 SDK and run `aros/build.sh` once in the fork.
2. Build with `aros/bin/aros-blood build --staticlib --emit-header prog.h -o libprog.a`.
3. Link the C program with `libprog.a -lblood_aros -lm`.

Limits that matter here:

- **Always call a Blood module from the same task.** Its thread-local variables are ordinary globals.
- Files, time, processes, signals, threads and networking return "function not implemented".
- A stack overflow is not caught.

Candidates for a first module: `oc_diff.c` (133 lines) and `oc_sse.c` (244 lines). The session store (1,329 lines) would gain most from memory safety but depends on jansson.

## Lessons

- Never pass `--gc-sections` when linking for AROS: it removes the startup code.
- Linux errno numbers, structures and flags are not AROS's. A runtime written for Linux has to translate them or refuse the call.
- The current loader copes with 32-bit relocations: since upstream 36a4cb4613 (2026-07-23) it keeps a module's sections in one block and retries below 2 GB. The fork's note said otherwise until it was corrected on 2026-12-29.
- **The build host's clang 23.1.5 has a known fault**, according to a warning in Blood: wrong code from loop vectorization at `-O2`/`-O3`, fixed in 23.1.8. This concerns Linux builds; the AROS SDK has clang 20.1.0.
- Blood's own tests can exhaust the machine: one uncapped run reached 20 GB. Run about 100 at a time under an 8 GB limit.

## Tests of the fork

Generated code for 7 other targets is unchanged. The 493 tests closest to the change pass, and 4,295 of the other 4,296. The one failure also happens on untouched 0.0.26; it comes from the clang warning above. On Arch, set `BLOOD_LIBLLVM=/usr/lib/libLLVM.so.23.1` for test runs, or 25 more fail. Don't leave it set: it also switches normal builds to libLLVM, and whether that has the same fault was not checked.

## See Also

- [Porting strategy](porting-strategy.md)
- [All-C client design](c-client-design.md)
- [Risks and open questions](risks-and-open-questions.md)
