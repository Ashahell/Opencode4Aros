# Harness² safe dispatch merged into phase-2

> Source: project work log (this repository), merge commit `7985c80` on `phase-2`, pushed to origin
> Collected: 2026-12-10
> Published: 2026-12-10

Branch `h2-safe-install` (`42c5ef9` the install guard and sandboxed `h2dispatch.sh`, `c1a1fd6`
the user-bus escape fix) was merged into `phase-2` after the H5 work was committed (`177f216`),
as merge commit `7985c80` "Merge h2-safe-install: h2run install guard and a sandboxed h2dispatch",
and pushed (`177f216..7985c80  phase-2 -> phase-2`). The branch was then deleted.

Conflicts, all resolved by keeping both sides:

- `Makefile` `TESTS :=`: phase-2's `test_h2_lib` and `test_h2_report` and the branch's
  `test_h2_guard`.
- `wiki/index.md`: phase-2's "Harness² on AROS" row and the branch's "Harness² safe dispatch" row.
- `wiki/log.md`: phase-2's entries first, then the branch's two.

Checks on the merged tree:

- `test_h2_guard`, `test_h2_tree`, `test_h2_oc`, `test_h2_prompts`, `test_h2_core`,
  `test_h2_lib`, `test_h2_report`, `test_h2_select`: all `rc=0` under `ASAN_OPTIONS=detect_leaks=1`.
- `tests/tools/h2dispatch_test.sh`: `h2dispatch: 0 failure(s)`.
- `tests/live/with-server.sh tests/live/h2run_guard.sh $PWD/build/host/h2run @BASE`:
  `h2run guard: 0 failure(s)` (cases A to E). Run directly, without `with-server.sh`, the script
  has no server and reports `h2run guard: 4 failure(s)`; that is not a guard failure.

Not verified: the AROS build of `h2run` with `h2_guard.c`.
