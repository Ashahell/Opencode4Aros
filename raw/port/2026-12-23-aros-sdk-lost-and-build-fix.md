# The aros-x86_64 SDK lost, and the full AROS build fixed

> Source: work on the build host, 2026-12-23
> Collected: 2026-12-23
> Published: 2026-12-23

- `build/sdk` held the only SDK found with tc_SpinLock in struct Task (the aros-x86_64 target). Claude ran the
  old `ci/sdk-freeze.sh` with the wrong tree while meaning to test a rewritten one; the script deleted the
  SDK and put the Dell's in its place. 39 folders searched, no other copy; /home has no snapshots.
- What was lost: Developer from Vulkan4Aros src/abi/v1/AROS, frozen 2026-12-09. Its toolchain folder held a
  Linux clang 23.1.5 that could not target AROS, so that copy could not build as it stood.
- To rebuild it: AROS commit 9c39558be3, the parent of 21200a1a87, is in the local git trees. Not tried.
- The wrong copy is `build/sdk-wrong-20261223`. Do not build releases with it.
- `ci/sdk-freeze.sh` now checks the tree, the tools and the compiler first, and moves an old SDK aside.
- `make aros` stopped at tests/unit/test_h2_lib.c: AROS has no mkdtemp. The test now makes its own folder.
- `make aros-dell` with a fresh `build/sdk-dell`: rc 0, "PASS gates: 33 file(s), r12=0, libpthread absent".
  The changed test has not been run on AROS.
