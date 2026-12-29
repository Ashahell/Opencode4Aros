# Blood on AROS: feasibility, a compiler target, and test results

> Source: work in the local fork ~/Work/blood-aros (branch aros, from Blood v0.0.26), 2026-12-28 and 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

Blood is a compiled language and toolchain (github.com/anomalyco/blood), version 0.0.26, early pre-alpha.
Its cryptography and TLS are unaudited. The project takes no outside pull requests.

## Question 1: can Opencode4Aros be ported to Blood?

Answer given 2026-12-28: not fully; keep the app in C.

- Blood has no AROS target. Its targets are Linux, macOS, Windows, Android, Apple devices and WebAssembly.
- Its Linux libraries expect mmap, pthread keys, dlsym and ELF thread-local storage.
- The Zune interface (about 3,900 lines of MUI macros and callbacks), networking, worker and updater rely on
  AROS calls, curl or OpenSSL.
- Updates to Blood can break existing code. The project decided on 2026-12-02 to write every AROS component in C.
- WebAssembly route (Blood to wasm, wasm2c to C, AROS compiler): the same test code gave an 8 KB wasm file that
  needs nothing from the operating system and ran correctly on Linux. The conversion to C and a run on AROS were
  not tried.
- Candidate modules named: oc_sse.c (244 lines), oc_diff.c (133 lines), the session store (1,329 lines, depends on
  jansson).

## Question 2: can Blood get an AROS target?

The owner asked for one, to be maintained by us. Stages:

1. Compiler target x86_64-unknown-aros (short name aros-x64): done.
2. Core runtime (memory, exit, errors), single task: done.
3. Files, console, time: not started. About 250 places in Blood's standard library are marked Linux-only.
4. Tasks and networking: not started; needs a design note first.
5. Zune from Blood: not planned.

State on 2026-12-29: in ~/Work/blood-aros, nothing committed, nothing pushed. Design note
docs/designs/2026-12-28-aros-target.md; the design reviewer's verdict was FITS.

Build: `AROS_SDKROOT` set to an ABIv1 SDK, `aros/build.sh` once, then `aros/bin/aros-blood build` for a program, or
`aros/bin/aros-blood build --staticlib --emit-header prog.h -o libprog.a` for a C program, which links
`libprog.a -lblood_aros -lm`.

### Runs on AROS

ABIv1, upstream 79f9976d5b, ISO built 2026-12-10, QEMU with 1 GB and with 6 GB of memory:

- hello: text printed.
- growable array: right answer.
- memory: about 1.5 GB allocated and freed in total, rc 0.
- index past the end of an array: stops with file and line, rc 101.
- C program calling a Blood static library: pass, 0 bytes lost over 500 calls.

aros_lint: 0 ERR on every program. Not tested on real hardware (the Dell).

### Limits

- One task only: thread-local variables are ordinary globals. A Blood module must always be called from the same task.
- Files, time, processes, signals, threads and networking return "function not implemented".
- A stack overflow is not caught.

### Lessons

- `--gc-sections` removes AROS's startup code.
- AROS and Linux differ in errno numbers, structures and flags. System calls go to `blood_aros_*` functions, which
  translate or fail.
- Correction, 2026-12-29: the fork's note first said that AROS loads each section at its own address, so 32-bit
  relocations fail above 2 GB. Wrong for current AROS: since upstream 36a4cb4613 (2026-07-23) the loader keeps a
  module's sections in one block and retries below 2 GB. No failure was ever seen.

## Blood's own tests

- Generated code for 7 other targets is byte-identical to stock 0.0.26.
- 493 tests closest to the change: pass. The other 4,296: 4,295 pass, 1 fails.
- The failure, "build_product persists and replays pgo_report", also happens on untouched 0.0.26. The test does not
  expect Blood's extra warning: "Clang 23.1.5 has a known loop-vectorization miscompile at -O2/-O3; upgrade to Clang
  23.1.8+". The build host has clang 23.1.5-1. The AROS SDK's clang is 20.1.0.
- 25 tests fail unless `BLOOD_LIBLLVM=/usr/lib/libLLVM.so.23.1` is set: Blood does not search Arch's folder. The
  setting also makes normal Blood builds use libLLVM instead of clang. Whether libLLVM 23.1 has the same miscompile
  was not checked.
- 19 tests launch a compiler, and it is the one running the tests. Run them with the fork's own compiler.
- An uncapped run of 4,789 tests grew one process to 20 GB and took the whole machine down. Rule since: about 100 tests
  at a time under `systemd-run --user --scope -p MemoryMax=8G -p MemorySwapMax=0`. Nine such batches still hit the
  limit and were rerun in smaller groups.
