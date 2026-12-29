# The diff module in Blood: a twin of app/oc_diff.c, proven equal, measured slower

> Source: spike s16 work on the build host, 2026-12-29 (`spikes/s16-blood-diff/`, build output `build/s16/`)
> Collected: 2026-12-29
> Published: 2026-12-29

## Question

`app/oc_diff.c` (133 lines of C) gets a twin written in Blood, called from C through a
static library. Do both give the same result, and how fast is each? The app itself does
not change. This was run as an experiment; an honest "slower" is a good result.

## Pages relied on, and what was taken from each

Skills (loaded with the skill tool, in this order):

- `karpathy-guidelines` — state assumptions, minimum code, surgical changes, verifiable
  success criteria. Used to keep the spike to the named files and to define each gate as
  a check that can fail (G4 proves difftest can fail).
- `blood` — the language and CLI. From `references/language.md`: `let x: T = 0` (no
  `let mut`), `mut` before the parameter name and at the call site, `@repr(C)`/`@derive`,
  if/while/for forms, `to_i32()` keeps the low bits when narrowing, char literals take
  their slot's type, `b"..."` auto-borrows to `[u8]`, `[T; N]` literals and `[e; N]`
  repetition. From `references/traps.md`: integer overflow is checked by default (so the
  number parsing wraps on purpose with `wrapping_mul`/`wrapping_add`/`wrapping_sub`),
  `bounds_check` on out-of-range slice writes, `blood test` exits 2 on zero matches (so
  the package carries its own tests). From `blood guide ffi`: `[T]`/`mut [T]` pass as
  `(ptr, size_t)`, flat `@repr(C)` structs pass as pointers (`mut s: S` -> `S *`), the
  static library returns 0 on a trap and `blood_last_trap_code()` must be checked at
  once on the same thread.
- `aros-development` — the AROS build recipe (staticlib + `x86_64-unknown-aros-clang`,
  `-lblood_aros -lm`), the lint-before-ship rule.
- `aros-architecture` — `archguard.py --src` and `aros_lint.py` as the two checks run on
  every AROS binary; the rule that a check is never edited to pass.
- `karpathy-llm-wiki` — the raw/wiki layout, the grounding invariant (every number in
  the wiki page exists verbatim in the raw), and the log/index formats.

This project's wiki:

- `wiki/index.md` — located the port articles; the Blood on AROS row is updated here.
- `wiki/port/blood-on-aros.md` — the fork's state and the recipe used here (staticlib,
  `-lblood_aros -lm`, the clang 23.1.5 warning, "never pass --gc-sections"); it also
  names `oc_diff.c` (133 lines) as a candidate first module, which is what this spike is.
- `wiki/port/porting-strategy.md` — the all-C decision of 2026-12-02; the spike does not
  change it (the app stays C; the twin is an experiment behind a static library).
- wiki search for `oc_diff` — `wiki/port/phase4-parity.md` line 13: the server sends
  per-file unified patches and `app/oc_diff.c` turns them into rows; that is the input
  shape the fuzz corpus and difftest use.

Vulkan4AROS wiki (read-only):

- `scripts/agent_lookup.sh blood relocation loader` — pointed at the two articles below.
- `raw/articles/2026-12-29-blood-compiler-target-for-aros.md` — the fork builds ABIv1
  static libraries for C hosts; one task only; `aros_lint` 0 ERR was the bar there too.
- `aros-v1-elf-loader-large-modules.md` — the 2026-12-29 addendum: since upstream
  36a4cb4613 the loader keeps a module's sections in one arena and retries 32-bit
  relocations below 2 GB, so `-mcmodel=large` modules load; `reloc32.py` counts what is
  left. Both spike binaries: 0 range-limited relocations.

Code read before writing anything: `app/oc_diff.h`, `app/oc_diff.c`,
`tests/unit/test_diff.c`, `tests/fuzz/fuzz_diff.c`, `tests/fuzz/replay.c`,
`~/Work/blood-aros/aros/tests/embed/` (the C-host pattern),
`~/Work/blood-aros/examples/c-host/words.blood` (mut call sites, array literals in
tests). Compiler runtime read for the trap contract: `compiler/llvm/ffi/cdylib_embed.blood`
(`write_trap_guard_reset`: the record is cleared before each guarded call, "so a healthy
call after a refused one answers zero"), confirmed empirically (below).

## What was built (all in `spikes/s16-blood-diff/`)

- `package.blood` + `bd.blood`: `bd_parse` and `bd_text`, `@export`ed, caller-owned
  buffers (`mut` slices, a `@repr(C) @derive(Copy)` summary for n/np/adds/dels). A row's
  text comes back as `off`/`len` into the input, never as a pointer. Eight `test` blocks
  cover the traps (strchr past the line, atoi white space and sign, one dropped CR, the
  `--- `/`+++ ` hunk end, empty-line context, huge numbers, counter wrap, NUL bytes in
  text, empty input).
- `glue.c`: `oc_diff_parse`, `oc_diff_text`, `oc_diff_free` with the interface of
  `app/oc_diff.h`, unchanged. It copies the text (parse stops at the first NUL, as
  `strdup` does; text keeps NUL bytes), allocates the arrays (one row per input line at
  most; the input line count is the bound — the parse loop adds at most one row per line
  and runs once per line), calls Blood, checks `blood_last_trap_code()` at once, and
  returns NULL on a trap, as the C returns NULL on OOM. `test_diff.c` and `fuzz_diff.c`
  link against it unmodified.
- `difftest.c`, `bench.c`, `build.sh`, `README.md` as the task names them. difftest's
  inputs: the 140 corpus files (parse and text), the six texts of `test_diff.c`, and
  100000 patches from a fixed-seed xorshift (seed 0x5EED2026): a quarter stay valid,
  the rest get 1-3 mutations (lines dropped, swapped, cut at a random byte, a '\r'
  added, empty lines, odd headers and first characters); every 100th also through
  `oc_diff_text`.

Traps kept exactly, as instructed: text ends at the first NUL in `oc_diff_parse` only;
`hunk_start`'s `strchr` finds a `-`/`+` on a LATER line when the header has none (the
Blood `find_byte` scans the whole buffer like `strchr`); `atoi` skips white space, takes
a sign, stops at the first other character (the six `isspace` bytes; the `-` of the
hunk header is consumed by `strchr`, so the digit run after it parses unsigned); one
trailing `\r` dropped in every kind of row; `--- ` before `+++ ` ends the hunk with no
row; an unknown first character ends the hunk; an empty line inside a hunk is context.

Numbers that do not fit an int are undefined in C. They are kept out of the comparison
(difftest's generated numbers stay below 1000, far inside an int), and a separate pass
runs them: the Blood side neither stops nor loops. What Blood returns: the digits accumulate mod 2^32
and the low 32 bits are kept (counters too, via `to_i32`), i.e. the same truncation gcc
gives `(int)strtol(...)` for values up to LONG_MAX; past LONG_MAX the C side is
ERANGE-and-undefined (glibc answers LONG_MAX, truncated to -1 for the 20-nine case) and
Blood wraps instead. Measured (difftest, not compared):

```
  @@ -99999999999999999999 +1 @@           -> blood n=2 old_no=1661992959
                                           -> C     n=2 old_no=-1
  @@ -2147483648 +1 @@                     -> blood n=2 old_no=-2147483648
                                           -> C     n=2 old_no=-2147483648
  @@ -9223372036854775807 +1 @@            -> blood n=2 old_no=-1
                                           -> C     n=2 old_no=-1
  @@ -9999999999999999999999999999 +1 @@   -> blood n=2 old_no=268435455
                                           -> C     n=2 old_no=-1
  @@ - +99999999999999999999 @@            -> blood n=2 old_no=1661992959
                                           -> C     n=2 old_no=-1
```

1661992959 = (10^20 - 1) mod 2^32; the unit test asserts it. The trap contract was
confirmed with a scratch probe: a call with `lines_len` 0 returns r=0 and
`blood_last_trap_code()` 4 (`bounds_check in bd:bd.push_row`), and the next healthy call
answers 0 — the record is per call, not sticky, so checking it after every call is right.

No real fault was found in `app/oc_diff.c`; the file was left alone. The two sharp edges
(the `strchr` that scans past the line, and `atoi`/counter overflow being undefined) are
the documented traps, reproduced, not faults to fix here.

## Gates (run 2026-12-29; `./spikes/s16-blood-diff/build.sh`, exit 0)

| Gate | What ran | Line copied from the output |
|---|---|---|
| G1 | `test_diff.c` unmodified + `glue.c` + `libbd.a` | `PASS diff: 24 checks, 0 failure(s)` |
| G2 | `fuzz_diff.c` + `replay.c` unmodified over the corpus | `PASS diff: 140 inputs` |
| G3 | `difftest` | `difftest: PASS: 101287 inputs compared, 0 difference(s)` |
| G4 | scratch copy of `bd.blood` with the CR drop removed | `difftest: FAIL: 101287 inputs compared, 16021 difference(s)` (exit 1) |
| G5 | G1 and G2 under `-fsanitize=address,undefined`, `ASAN_OPTIONS=detect_leaks=1` | `PASS diff: 24 checks, 0 failure(s)` and `PASS diff: 140 inputs`, no report |
| G6 | `blood test`, `blood check`, `blood lint` in the package | `ok listed=0 picked=8 executed=0 passed=8 failed=0 skipped=0 refused=0 cached=8`, `ok: check`, `ok: 0 lint findings` |
| G7 | AROS `difftest` and `bench` | `[SUMMARY] 2 file(s) checked: 0 ERR, 0 WARN, 14 OK`; `difftest alloc sections 9 range-limited relocations: 0`; `bench alloc sections 9 range-limited relocations: 0` |
| G8 | `bench` on Linux | table below |
| G9 | `archguard.py --src spikes/s16-blood-diff` | `[SUMMARY] 4 source file(s): 0 ERROR, 0 DISCUSS (not discussed), 0 WARN` (exit 0) |
| G10 | `check_evidence.py` on the wiki page | `2 fidelity suspect(s), 0 evidence error(s), 0 unreferenced raw file(s)` (exit 0) |

G10 detail: the two fidelity suspects are "1.3" and "14.5", substring artifacts of
"1.37x" and "14.58x"; both appear verbatim in this record, so they are not mismatches.

G4 detail: `build/s16/g4/pkg/bd.blood` is a copy with the one line
`if l > 0 && s[off + l - 1] == '\r' { l = l - 1 }` replaced by a comment; difftest
reports 20 sample DIFF lines (row len differs on inputs with CR) and counts 16021.

## G8: bench (Linux, build host, `-O2`, one run of `build.sh`)

Protocol: patches of 1,000 / 10,000 / 100,000 lines, shapes mostly context, mostly
changes, very long lines (4096 bytes each); 7 measurements per mode, each at least
200 ms; the three modes (C ref, glue+Blood, Blood call alone on preallocated buffers)
take turns going first within a measurement; `gettimeofday`; median and minimum per
call; the two results were checked equal for every case (`bench: ok (results equal
everywhere)`). "glue cost" = median(glue) - median(blood): the copy, the allocation and
the conversion the glue adds on top of the Blood call.

```
bench: 7 measurements per mode, each at least 200 ms; build -O2
lines   shape    |   C med ms   glue med  blood med | glue/C med glue/C min
1000    context  |     0.0065     0.0167     0.0081 |     2.56     2.55
        min ms: C   0.0065  glue   0.0166  blood   0.0078 | glue cost (glue-blood med)   0.0087 ms
1000    changes  |     0.0065     0.0088     0.0049 |     1.37     1.37
        min ms: C   0.0064  glue   0.0088  blood   0.0048 | glue cost (glue-blood med)   0.0040 ms
1000    long     |     0.1157     1.6874     0.8087 |    14.58    14.58
        min ms: C   0.1156  glue   1.6852  blood   0.8085 | glue cost (glue-blood med)   0.8787 ms
10000   context  |     0.0630     0.1697     0.0815 |     2.70     2.69
        min ms: C   0.0629  glue   0.1694  blood   0.0789 | glue cost (glue-blood med)   0.0882 ms
10000   changes  |     0.0644     0.0896     0.0499 |     1.39     1.39
        min ms: C   0.0644  glue   0.0892  blood   0.0493 | glue cost (glue-blood med)   0.0396 ms
10000   long     |     5.4714    20.8778     8.0898 |     3.82     3.81
        min ms: C   5.4488  glue  20.7846  blood   8.0840 | glue cost (glue-blood med)  12.7880 ms
100000  context  |     1.3338     2.6018     0.8545 |     1.95     1.94
        min ms: C   1.3248  glue   2.5738  blood   0.8431 | glue cost (glue-blood med)   1.7473 ms
100000  changes  |     0.6754     0.9894     0.5202 |     1.46     1.45
        min ms: C   0.6752  glue   0.9818  blood   0.5166 | glue cost (glue-blood med)   0.4692 ms
100000  long     |    83.2106   229.3370    80.9420 |     2.76     2.78
        min ms: C  82.5604  glue 229.1341  blood  80.9337 | glue cost (glue-blood med)  148.3950 ms
bench: ok (results equal everywhere)
```

Reading: the Blood twin is slower through the glue in every case, 1.37x to 14.58x. The
glue's copy and allocation is the largest part on long lines (148.4 ms of the 229.3 ms
on 100000 lines of 4096 bytes: the glue copies the patch and allocates the arrays per
call, as the C does with strdup). The Blood call alone on preallocated buffers is
faster than the C ref on most shapes, 0.64x to 1.29x (0.85 vs 1.33 ms context and 0.52
vs 0.68 ms changes at 100000 lines), because the C ref pays strdup, realloc growth and
malloc pairs per call while the Blood-direct mode writes into caller-owned buffers. On
the long-line shapes Blood is slower at 1000 and 10000 lines (6.99x and 1.48x) and
level at 100000 (0.97x); the likely cost at the small sizes is the byte loops — the C's
`strchr`/`memcpy` come from glibc (vectorised), Blood's per-byte scan is not — and at
400 MB both are dominated by moving the patch through memory.
Timings vary run to run (the first run gave 93.0 ms for the 100000-long C case against
83.2 ms here); the table is one run, copied.

## Notes and findings

- The Linux Blood build prints the known warning, reported not fixed:
  `warning: Clang 23.1.5 has a known loop-vectorization miscompile at -O2/-O3; upgrade to Clang 23.1.8+ or set BLOOD_CC to another Clang 16+ driver`
  The AROS SDK builds use clang 20.1.0 and printed no warning.
- `BLOOD_JOBS=2` throughout; everything was built one thing at a time (10 GB limit).
- The AROS `difftest` and `bench` were built for AROS and pass both checks; they were
  not run here (AROS programs cannot run in this session). The owner runs them in the
  VM; difftest on AROS reads `tests/fuzz/corpus/diff` from the repo, so it must be run
  from a checkout that has it.
- `build/s16/` holds all build output: `libbd.a`/`bd.h` (Linux), `aros/libbd.a`/`bd.h`,
  `aros/difftest`, `aros/bench`, the gate binaries, `g4/` (the mutation scratch),
  `probe.c`/`probe2.c` (scratch), `build_sh.log` (the full run this record copies from).
- The Blood module allocates nothing inside the call (all output goes to caller
  buffers), so the measured Blood time is compute plus the FFI boundary.