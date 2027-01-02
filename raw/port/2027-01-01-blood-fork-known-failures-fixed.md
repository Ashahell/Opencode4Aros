# The known 0.0.30 test failures, fixed

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

The three failures recorded with the fork's move to 0.0.30 were all tests leaking the host environment, not code faults. Fixed in `~/Work/blood-aros` (branch `aros`, commits `959113f60` and `3bf4375d2`); the fork's own record is `aros/wiki/2027-01-01-known-failures-fixed.md` there.

- `host_tool: precedence for BLOOD_LLVM_BIN...` used `cc_path: "/usr/bin/clang"`, which resolves on any machine with a system LLVM install, so the cc-sibling step found the host's own `llvm-profdata` before the Homebrew keg the test expected. The case now uses a `cc_path` in the scratch dir that never resolves.
- `build_product persists and replays pgo_report` compared build stderr verbatim with the receipt's `pgo_report`. A real compile on a known-bad Clang 23.1.x prints the version warning first. The test now drops `warning: Clang 23.1.` lines before comparing.

Verified with the fork's own compiler: `compiler/drive/build/` and `compiler/drive_core/toolchain/` (546 tests) and `compiler/drive_core/` + `compiler/llvm/runtime/` (1096 tests) all pass; `aros/check.sh` passes. These are upstream test fixes, so they will be re-merged from upstream on the next upgrade; they stay in the fork until then.
