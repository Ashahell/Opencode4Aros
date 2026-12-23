# The worker's stack fix proven on AROS and installed on the Dell

> Source: QEMU and Dell runs, 2026-12-23
> Collected: 2026-12-23
> Published: 2026-12-23

Follows [Worker stack overflow](2026-12-23-worker-stack-overflow.md). Test: pair with a private
`opencode serve` 2.6.7 (`OPENCODE_FLAGS=machines`), then `tools.machine.copy` of a 202800-byte file
from the worker to the server and back, compared by sha256.

| Worker | Stack | Where | Result |
|---|---|---|---|
| 1.0.0 | 40960 | QEMU | connects, then the guest dies during the copy, 2 of 2 runs; first run: Software Failure 80000004 in task RAM |
| 1.0.0 | 200000 | QEMU | copies intact |
| new | 40960 | QEMU | copies intact; join, reconnect, a model's read and write also pass |
| new | 40960 | Dell | copies intact |

- clang frame of `oc_link_seal`: 0x10058 bytes before, 0x68 now; `oc_link_open`: 0x10068 and 0x78.
- The Dell was not at risk: S:ATCP-Startup sets `Stack 200000` before the worker starts.
- Installed on the Dell as SYS:Utilities/OpenCode/ocworker: 10219824 bytes, sha256 587e4beb3c89...
  (commit 0ef4b40). The 1.0.0 worker is kept as ocworker.100. After a reboot it starts by itself.
- OpenCode and OCUpdate on the Dell are still 1.0.0.

Found on the way:
- **The Dell's pairing is orphaned.** The server "dell5" was paired with was a scratch one, and its data
  is gone (0 rows in `machine` in both databases on the build host). The worker retries every 3 s and
  cannot connect until it is paired again.
- **Commands fail with OpenCode 2.6.7:** "Machine.spawn: worker does not support output-file; update
  opencode-worker on that machine". File calls work. Nothing in our code or wiki mentions output-file.
- rtl8139 on QEMU carried the link here; the older note that the join got no welcome did not repeat.

Build: `build/sdk` on this host holds the host's clang 23, not the release compiler, and no longer builds
AROS programs. Used instead: `build/sdk-llvm`, frozen from Vulkan4AROS `core-pc-x86_64-llvm` and
`toolchain-llvm-x86_64` (clang 20.1.0), through `AROS_SDKROOT`. `make aros` stops there at
tests/unit/test_h2_lib.c (no `mkdtemp` in that SDK), so the worker was built with its own Makefile command
and passed ci/aros-gates.sh and aros_lint (0 ERR). `build/src` and `build/deps` were missing and were
fetched and rebuilt with ci/build-deps.sh.
