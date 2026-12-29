# The diff module in Blood on AROS: equal to the C, and about as fast

> Source: check of spike s16 by the dispatching session, 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

The spike was written by OpenCode with `nvidia/qwen/qwen4-35b-a3b` through `tools/h2/h2dispatch.sh` (123 messages). Its
record is 2026-12-29-blood-diff-spike.md. This is what was run afterwards by another session.

## Linux, rerun in a fresh clone

- `spikes/s16-blood-diff/build.sh`: exit 0, every gate as in the record; speed ratios 1.36 to 14.45.
- Gap in the spike: `difftest` had not run under the sanitizers (G5 asked for it). Done here with
  `-fsanitize=address,undefined`: `difftest: PASS: 101287 inputs compared, 0 difference(s)`, no report.

## AROS

ABIv1, upstream 79f9976d5b, ISO built 2026-12-10, QEMU with KVM; the AROS binaries as the spike's `build.sh` made them.

- `difftest` with the corpus on the ISO, 2 GB of memory: `difftest: PASS: 101287 inputs compared, 0 difference(s)`, rc 0
  (2026-12-29-blood-diff-aros-difftest.png).
- `bench`, alone in a VM with 5 GB: `bench: ok (results equal everywhere)`, rc 0 (2026-12-29-blood-diff-aros-bench.png).
  Medians in ms per call; one run. "glue" is Blood called through `glue.c`, as the app would call it; "blood" is the Blood
  call alone.

| Lines | Shape | C | glue | blood | glue/C |
|---|---|---|---|---|---|
| 1000 | context | 0.0342 | 0.0348 | 0.0143 | 1.02 |
| 1000 | changes | 0.0239 | 0.0224 | 0.0107 | 0.94 |
| 1000 | long | 2.4849 | 2.6485 | 0.8321 | 1.07 |
| 10000 | context | 0.2701 | 0.2779 | 0.0866 | 1.03 |
| 10000 | changes | 0.1656 | 0.1520 | 0.0499 | 0.92 |
| 10000 | long | 24.4418 | 26.3536 | 8.2460 | 1.08 |
| 100000 | context | 2.6162 | 2.7563 | 0.8278 | 1.05 |
| 100000 | changes | 1.5816 | 1.4998 | 0.4590 | 0.95 |
| 100000 | long | 244.8461 | 267.4680 | 82.7810 | 1.09 |

The Blood call takes about the same time as on Linux for the larger patches; the C is slower on AROS. Likely cause, not measured: the text and memory
functions of the C library.

Not run: the Dell, and the module inside the app.
