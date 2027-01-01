# A build of the app with the Blood diff and parser, and its lock

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

Work on branch `blood`, a worktree of its own. C stays the default, and `phase-2` and the releases use no Blood.

## The build

OpenCode wrote the first version (NVIDIA-hosted Qwen4 35B-A3B, about 37 minutes); it was reviewed, corrected and committed as `82ec380`.

- `blood/` holds both modules as one package, `bd.blood` (the diff, spike s16) and `bs.blood` (the event-stream parser, spike s17), with the C sides `glue_diff.c` and `glue_sse.c`.
- `make BLOOD=1 TARGET` builds the host programs with them in `build/host-blood`: `app/oc_diff.c` and the parser part of `ocore/src/oc_sse.c` are left out by `#ifndef OC_BLOOD`. The thread-sanitizer programs stay C.
- `blood/aros.sh TARGET` links the AROS app, `oclive` and two lock tests after `make aros`.
- The app calls the diff on its main task and the parser on its network task, and only one task may be inside Blood at a time on AROS. `blood/ocb_lock.c` is one lock around every Blood call. It waits; spike s17's guard refused the second task.

Found in review and corrected before the commit:

- `h2run`, `test_h2_select`, `h2seq`, `test_core` and `oclive` did not link with `BLOOD=1`.
- The Blood rules stood before `all`, so a bare `make` would have built the Blood library instead of running the tests.
- One rule with two targets started two Blood builds at once under `-j`.
- The AROS lock test did not count the tasks inside Blood.

## Linux

- The full `make test`, with `BLOOD=1` and without: both exit 0, 105 PASS lines each.
- Live against OpenCode 2.6.7 with `BLOOD=1`: app 147 checks, undo 11, core 9, 0 failures.
- `make BLOOD=1 blood-locktest`: diff 359456 calls, parser 3286 streams, 0 wrong, highest inside 1. Without the lock: highest inside 2, FAIL, as it must.

These ran before the lock fix below, whose one line is compiled for AROS only.

## AROS: the first run hung

In QEMU, on both targets, every program with both modules stopped at its first Blood call: no window, no output, processors idle. The C app passed in the same VM, and so did spike s17's `tasktest`. A lock test that wrote a line per step stopped at the first `oc_diff_parse`.

Cause: the lock initialises its semaphore on first use, by changing a state from 0 to 1 with a compare-and-exchange. The expected value was 1 instead of 0 (`int want = 1`), so the exchange never succeeded and the first task waited for ever for another one to finish. The Linux side is a static pthread mutex, so no Linux test runs that code. The review missed it. Fix: `int want = 0`.

## AROS after the fix

QEMU, 4 processors configured, a throwaway OpenCode 2.7.0 server, a test project with one changed file of 295 lines. `aros_lint`: 0 ERR on 4 programs per target.

| | aros-x86_64 | aros-x86_64-dell |
|---|---|---|
| App with Blood: connect, prompt, reply, file view | PASS | PASS |
| Changes side by side, Blood and C | 1 file, 29 rows, both | 1 file, 29 rows, both |
| `locktest` | 184238 diffs, 1781 streams, 0 wrong, highest inside 1, PASS | 196742 diffs, 1657 streams, 0 wrong, highest inside 1, PASS |
| `locktest-nolock` | highest inside 2, 0 wrong, FAIL | highest inside 2, 0 wrong, FAIL |
| App size, Blood | 11172728 bytes | 11174768 bytes |
| App size, C | 10709176 bytes | 10711184 bytes |

- The first app run in a fresh VM shows 0 changed files, with C as well as with Blood; the second run shows them. The comparison above therefore ran after a first C run. Why was not looked into.
- The lock test needs 1000 rounds of each task. Its pause inside the lock (`Delay(1)`, 20 ms, every 6400 calls) was calculated and turned out to fit.
- Without the lock two tasks were inside Blood, but no result was wrong. The test shows the overlap, not damage from it.

## Not tested

- The Dell.
- Speed inside the app, and a run of an hour or more.
- The rows were compared by number, not by content, inside the app.
