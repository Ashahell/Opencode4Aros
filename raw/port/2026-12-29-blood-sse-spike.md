# The event-stream parser in Blood (spike s17)

> Source: project work log, spike s17, 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

`spikes/s17-blood-sse/`: the parser half of `ocore/src/oc_sse.c` in Blood. The queue and the reconnect policy stay in C.
The app does not use it.

## Who did what

`nvidia/qwen/qwen4-35b-a3b` in OpenCode, sandboxed, wrote `bs.blood`, `glue.c`, `difftest.c` and `bench.c`. It hit its limit of
7200 s before the build script, README, notes and AROS builds; about 50 minutes had passed before it wrote any code. Its sanitizer
run covered only `difftest`, with leak checks off. Claude reran everything, added the missing parts and ran it on AROS.

## Design

`bs_step` consumes input until it must stop and says why: input used up, event ready, comment, a buffer must grow, limit
broken. The caller owns every buffer. `glue.c` grows the buffers, runs the callbacks and loops; a trap in Blood fails the
stream as a broken limit does. A callback that resets the parser from inside itself is not covered by any test.

## Results

`build.sh`: exit 0. Linux, plain and under `-fsanitize=address,undefined` with leak checks:

- `test_sse.c`, unmodified: 134 checks, 0 failures. `fuzz_sse.c` with `replay.c`, unmodified: 196 inputs.
- `difftest: PASS: 140988 streams compared, 11680024 feeds compared, 0 difference(s)`; the feeds of both parsers are counted.
  27 of the streams test the size limits. It compares callbacks and state after every feed, not the buffer capacities.
- `difftest` can fail: with `retry` accepting bytes above '9' it reports 12807 differences.
- Blood: 15 tests, check and lint pass. The AROS programs: 0 ERR in `aros_lint`, 0 range-limited relocations.

AROS, ABIv1 79f9976d5b in QEMU with KVM and 5 GB (2026-12-29-blood-sse-aros.png): the same `difftest: PASS` line.

`bench`, median MB/s, one run each; "ratio" is Blood's time over the C's, below 1 is faster:

| Event | Chunk | Linux C | Blood | ratio | AROS C | Blood | ratio |
|---|---|---|---|---|---|---|---|
| 192 bytes | 1 | 659.49 | 42.25 | 15.610 | 419.50 | 46.65 | 8.993 |
| 192 bytes | 1400 | 1456.51 | 5268.93 | 0.276 | 961.02 | 3829.90 | 0.251 |
| 192 bytes | 16384 | 1443.71 | 5786.72 | 0.249 | 960.29 | 4012.78 | 0.239 |
| 4 KB | 1 | 682.83 | 42.59 | 16.031 | 458.12 | 47.16 | 9.714 |
| 4 KB | 1400 | 1688.78 | 18837.30 | 0.090 | 1222.28 | 13270.98 | 0.092 |
| 4 KB | 16384 | 1681.42 | 33058.20 | 0.051 | 1235.77 | 19102.81 | 0.065 |
| 1 MB | 1 | 651.16 | 42.44 | 15.344 | not run | | |
| 1 MB | 1400 | 1447.85 | 7665.90 | 0.189 | not run | | |
| 1 MB | 16384 | 1461.43 | 8745.61 | 0.167 | not run | | |

The VM was stopped before the 1 MB rows were done.

## Why Blood is faster here: the algorithm, not the language

The C handles one byte at a time; Blood finds the next line end with `std.bytes.find_byte2` and copies the run. A scratch copy
of the C parser with `memchr` and `memcpy` in the same places also passes `difftest` with 0 differences. Its Linux medians, in a separate run:

| Event | Chunk | Bulk C, MB/s | Blood, MB/s | ratio |
|---|---|---|---|---|
| 192 bytes | 1 | 214.07 | 42.67 | 5.017 |
| 192 bytes | 1400 | 17072.48 | 5250.14 | 3.252 |
| 192 bytes | 16384 | 17596.91 | 5776.32 | 3.046 |
| 4 KB | 1 | 179.39 | 42.99 | 4.173 |
| 4 KB | 1400 | 45045.32 | 18993.94 | 2.372 |
| 4 KB | 16384 | 52659.42 | 33526.92 | 1.571 |
| 1 MB | 1 | 182.60 | 42.87 | 4.259 |
| 1 MB | 1400 | 8973.92 | 7615.65 | 1.178 |
| 1 MB | 16384 | 9165.87 | 8684.76 | 1.055 |

The bulk C is not in the repository and was not timed on AROS.

Not run: the Dell, and the module inside the app.
