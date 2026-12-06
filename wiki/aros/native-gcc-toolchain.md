# Native gcc Toolchain on AROS

> Sources: project work log, 2026-12-04
> Raw: [Native gcc log](../../raw/port/2026-12-04-native-gcc-log.md); [Dell run](../../raw/port/2026-12-04-native-gcc-dell-run.md); [Phase 5 rest](../../raw/port/2026-12-04-phase5-gnu-tools-autostart.md); [Git cross-build and tests](../../raw/aros/2026-12-06-git-cross-build-and-tests.md)
> Updated: 2026-12-06

## Overview

gcc 16.2.0 and binutils 2.47 run natively on AROS x86_64, built as a Canadian cross from GNU sources with AROS's own diffs. One build exists per struct layout: `build/sdk` (QEMU lane) and `build/sdk-dell` (the Dell). The machines already hold the SDK headers, link libraries and startup.o in `SYS:Developer`, so only the 160 tool files are installed there. C only; no libstdc++ on the machine.

## Build and install

- `ci/nativegcc-cross.sh` builds the Linux cross tools and target libgcc/libstdc++.
- `ci/nativegcc-collect.sh [SDK]` builds collect-aros (host and AROS).
- `ci/nativegcc-native.sh [binutils|gcc|all] [SDK]` builds the native tools.
- `TOOLS_ONLY=1 ci/nativegcc-stage.sh [SDK]` stages and packs a tar.
- AROS-side fixes are kept as patches in `ci/patches/` (gcc16-*, binutils-*, collect-aros-*). The pthread/getrusage/stack shim is `ci/nativegcc-pthread.c`.
- Delivery: `tests/tools/ocfetch -x IP PORT /x.tar SYS:` over HTTP unpacks the tar into `SYS:Developer`. This is much faster than the agent's puts.
- Use: `Developer:bin/gcc -o RAM:x RAM:x.c`. gcc defaults to `-mcmodel=large -mno-red-zone`, and the tools give themselves an 8 MB stack, so no `Stack` command is needed.
  > **Status: Outdated (2026-12-04)** — the 8 MB stack was never applied (see the Run line below); the builds passed with the caller's stack.

## AROS pitfalls found

- **libpthread** from the SDK faults before main on the guest. The emutls calls are served by a single-threaded shim instead.
- **getrusage** faults in posixc. ld called it at start.
- **Paths** need several fixes:
  - No `..`, and the separator for path lists is `;`.
  - Never add `/` after `:` or `/`.
  - No `.` entry: gcc's `dir/.` folder test had to change, otherwise `-lgcc` is not found.
  - The sysroot is `SYS:Developer`.
- **vfork()** child faults at PC 0 on the Dell's SMP kernel once its program ends, and the parent hangs. gcc's pex and collect-aros now run tools with SystemTags. The same happened to git 2.55.0 on the Dell (2026-12-06): `git fsck` left `RAM:git/git` and a `vfork()` process that `Break C` did not end; on QEMU (posixc.library 0.40) git's remote helper failed instead with `can't dup helper output fd: Bad file number`. See [Git cross-build and tests](../../raw/aros/2026-12-06-git-cross-build-and-tests.md).
- **Shell command lines** are cut at about 512 bytes. Long tool lines go through a response file.
- **SystemTags child stderr** is lost unless `SYS_Error` is passed explicitly.
- **popen()** fails in posixc. Tools that run another posixc program close the parent's open files when they exit.
- **Run** gives a program a 131072-byte stack. The weak `__stack` in startup.o lets a program ask for more.
  > **Status: Outdated (2026-12-04)** — startup.o has no `__stack` variable, so `int __stack` in the shim did nothing; a probe linked with it got the caller's 200000 bytes. The shim now swaps to an 8 MB stack in a program entry (see [GNU Tools on AROS](gnu-tools-on-aros.md)). The installed gcc tools were linked before that change.

## Status

- Passes on the QEMU lane, including after a reboot.
- Passes on the Dell twin: two-file builds, and compile errors are reported.
- Passes on the real Dell after a reboot cleared the processes the vfork builds had left hung. A hello build took 10007 ms, and no gcc processes are left behind.

## See Also

- [Phase 5 Machine Worker](../port/phase5-worker.md)
- [Phase 0 Results](../port/phase0-results.md)
- [GNU Tools on AROS](gnu-tools-on-aros.md)
