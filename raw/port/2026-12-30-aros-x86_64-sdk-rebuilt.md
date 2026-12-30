# The aros-x86_64 SDK rebuilt, and that target run on AROS

> Source: project work log, 2026-12-30
> Collected: 2026-12-30
> Published: 2026-12-30

## The SDK

- AROS commit 9c39558be3 (parent of 21200a1a87), cloned with its submodules into `build/aros-old/AROS`; build tree
  `build/aros-old/core`; own copies of the clang 20.1.0 toolchain and of the port sources. Configured with
  `--target=pc-x86_64 --with-toolchain=llvm --with-llvm-version=20.1.0 --with-aros-toolchain-install=... --with-portssources=...`.
- First `make` stopped at m68kemu.library: `__crt_curlocale` undefined. The copied toolchain's libc++.a and libc++abi.a were
  built for a newer AROS. Moving `.installflag-llvm-libcxx-20.1.0-x86_64` and `.installflag-llvm-libcxxabi-20.1.0-x86_64`
  out of the toolchain made the build compile both again. Second `make`: rc 0, about 20 minutes with 6 jobs.
- `ci/sdk-freeze.sh build/aros-old/core build/aros-old/toolchain` (absolute paths): rc 0. `tc_SpinLock` is in exec/tasks.h.
- Not a copy of the lost SDK, which was frozen on 2026-12-09 from another tree.
- `make distfiles` in the same tree gave the ISO for the VMs.

## The libraries

- `make aros` with the new SDK stopped at test_noise: `__crt_curlocale` undefined, this time from jansson, OpenSSL and curl in
  `build/deps/aros`, built 2026-12-23 against the newer AROS.
- `ci/build-deps.sh` against the new SDK made a second set. `ci/aros-env.sh` now pairs them: `build/sdk` with `build/deps/aros`,
  `build/sdk-dell` with `build/deps/aros-dell` (the 2026-12-23 set, renamed).
- After that, with nothing set by hand, `make aros` and the Dell build both end rc 0, "PASS gates: 33 file(s), r12=0, libpthread
  absent", aros_lint 0 ERR. OpenCode, ocworker, OCUpdate and oclive are byte for byte the files tested below.

## In QEMU, on the AROS of the same build (exec 51.17), rtl8139, 1 MB stack, OpenCode 2.6.7 on the host

| Test | Result |
|---|---|
| struct Process as compiled against the running AROS | matches: Task 304 bytes, pr_MsgPort at 304 |
| 17 unit test programs, test_h2_lib among them | all PASS |
| test_app | 129 checks, 0 failures |
| oclive 45 s with drive.py | 7 checks, 0 failed, ws 8/8 |
| OpenCode: prompt, reply, tabs, status, DROP=, ARexx | PASS desktop, 5 runs; ARexx as on 2026-12-29 |
| ocworker | a model read a file and wrote one |
| OCUpdate STATUS | target aros-x86_64, works with 2.4.0 to before 2.7.0 |

- A probe compiled with `build/sdk-dell` crashed on this AROS (0x80000003 in RemHead). The two builds are not interchangeable.
- Failures on the way were in the test scripts: a server folder inside this git repository, `RAM:` instead of `/RAM` for
  test_mproc (which then used a NULL process), fixtures not copied, TABS and DROP in one run.

Not tested: the release packages, the installer, a real update, real hardware, the Dell build made with the renamed libraries.
The SDK is in git-ignored `build/` on one machine, with no backup.
