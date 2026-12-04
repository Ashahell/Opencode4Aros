# Native gcc 16.2.0 on AROS: build and install log

> Source: project work log (this repository): ci/nativegcc-*.sh, ci/patches/, tests/tools/ocfetch.c
> Collected: 2026-12-04
> Published: 2026-12-04

## Why

The Phase 5 exit run needs a host session to build an AROS C project on AROS. Neither the QEMU lane image nor the Dell had a C compiler. The Vulkan4Aros tree had no ready gcc either, so binutils and gcc were built from GNU sources with AROS's own diffs.

## Sources and steps

- GNU sources gcc-16.2.0.tar.xz and binutils-2.47.tar.xz from ftp.gnu.org, signatures checked; patched with AROS's `tools/crosstools/gnu/gcc-16.2.0-aros.diff` and `binutils-2.47-aros.diff` from the Vulkan4Aros v1 AROS tree. gmp, mpfr and mpc build in-tree from AROS portssources (gmp with its AROS diff).
- Stage 1, `ci/nativegcc-cross.sh`: x86_64-aros cross binutils and gcc (C, C++), libgcc and libstdc++ (built with `-O2 -g0 -mcmodel=large -mno-red-zone`) on Linux, sysroot `build/sdk/Developer`.
- `ci/nativegcc-collect.sh [SDK]`: collect-aros (gcc's linker driver on AROS) from a private patched copy of the v1 `tools/collect-aros`, once for the host and once for AROS (installed as libexec `collect2` and `collect-aros`).
- Stage 2, `ci/nativegcc-native.sh [binutils|gcc|all] [SDK]`: Canadian cross, build=linux, host=target=x86_64-aros, prefix `/Developer`, for `build/sdk` (QEMU lane) and `build/sdk-dell` (the Dell's struct layout).
- `TOOLS_ONLY=1 ci/nativegcc-stage.sh [SDK]`: 160 files under `Developer/` (bin, libexec/gcc, lib/gcc with libgcc.a and gcc's own headers). Both machines already have the SDK headers, link libraries and startup.o in `SYS:Developer`, so only the tools are shipped. The tar is 119562240 bytes (Dell) and 119541760 bytes (QEMU).
- Delivery: `tests/tools/ocfetch.c`, a small HTTP/1.0 fetcher; `ocfetch -x IP PORT /x.tar SYS:` unpacks a ustar archive. The Dell fetched its tar from a short-lived `python3 -m http.server` bound to the host's LAN address in 55337 ms; the Dell twin (QEMU) in 31396 ms. The agent's own puts are far slower.

## Bugs found and fixes

1. The SDK's libpthread faults before main on the guest (its init calls `__stdc_set_taskexit`, missing from the guest's stdc.library; the crash shows in strlen). bfd, gcc and libstdc++ keep thread_local data, which becomes emutls and calls pthread_once, key_create, get/setspecific and mutex lock/unlock. Fix: `ci/nativegcc-pthread.c`, a single-threaded shim (archive `libocpthread.a`, pulled in with `-Wl,-u,pthread_once`).
2. AROS posixc `getrusage` faults; ld calls it at start for `--stats` timing. The shim's getrusage reports zero usage.
3. AROS paths. No `..` (a parent is an empty part), so `make-relative-prefix` pops components instead; PATH_SEPARATOR is `;`; no `/` is added after `:` or `/` in temp names (`T:/x` is wrong); lrealpath returns the name as is; ld's search joins skip the slash after `:` or `/`. The tool folder gcc builds holds `..`, so `as` is placed beside cc1 in libexec. gcc's sysroot must be absolute at configure time, so `aros64.h` sets `TARGET_SYSTEM_ROOT "SYS:Developer"` under `__AROS__`.
4. `-lgcc` not found: gcc tests library folders with `stat("dir/.")`, and AROS has no `.` entry, so no `-L` reached ld. Patch: on AROS, stat the folder itself (gcc16-aros-isdir.patch).
5. collect-aros `popen()` returns NULL with errno 0 on AROS. Patch: run the command with SystemTags, output to a temp file, read that file.
6. collect-aros's ld script came out empty, so `__eh_frame_start` was undefined. The script file was opened before the nm/objdump runs, and their exit closed the parent's open files. Patch: open the script after those runs.
7. On the Dell's SMP kernel (and the Dell twin under QEMU) a `vfork()` child faults at PC 0 (`0x80000003 Illegal address access`, serial log `[PF-DBG] CR2=0000000000000000 IP=0000000000000000`) once the tool it ran ends; the parent then waits forever, and each run left gcc, collect-aros and `vfork()` processes behind. The QEMU lane image does not do this. Patch: gcc's libiberty pex and collect-aros run children with SystemTags, synchronously, with no vfork.
8. The AROS shell cuts a command line at about 512 bytes (a 600-character test line arrived as 505 chars). gcc's line for collect-aros is longer. Patch: pex passes arguments longer than 400 bytes in a response file (`@T:...`); cc1, as and collect-aros read it.
9. A SystemTags child's stderr is lost by default. Passing `SYS_Error` as the caller's `pr_CES` makes compiler errors reach the caller.
10. Programs started with Run got a 131072-byte stack (`Status FULL`), whatever the shell's `Stack` setting. The shim sets `int __stack = 8 << 20;` which startup.o's weak `__stack` swaps to before main.

## Results

- QEMU lane: `Developer:bin/gcc -o RAM:hn RAM:hn.c` printed "built on AROS by gcc 16.2.0"; after a reboot a two-file build (`gcc -c` then `gcc -O2 -o RAM:m RAM:m1.c RAM:m2.o`) printed "2+3=5". The install in `SYS:Developer` survives reboots.
- Dell twin (the Dell's stick under QEMU, 4 CPUs): the same two-file build and hello passed with no processes left behind; a source error printed `error: 'x' undeclared`.
- Timings on the QEMU lane: `gcc -c` 219 ms, the two-file link 660 ms. On the Dell twin a hello compile took 6969 ms.
- ld warns "missing .note.GNU-stack section implies executable stack"; harmless on AROS.
