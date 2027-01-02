# Pure decision port done, 2027-01-02

Every pure decision half of the shipped code is now in Blood,
wired through `glue_*.c` under `OC_BLOOD` with C fallbacks kept
for the plain build: store (bt/bj), view (bv), rexx (bx), mfs
(bm), mproc (bp), ws (bw), net (bn), app done() (by), worker
(bk), Zune GUI (bg). Commits on `blood`: `528d499` (bw),
`75c0e74` (bn), `3705fb8` (by), `1ca9153` (bk), `7496c85` (bg).
Verified at `7496c85`: `blood test` 147 pass, `make BLOOD=1
test` and `make test` pass, `blood/aros.sh aros-x86_64-dell`
PASS (7 programs, `aros_lint` 0 ERR). Nothing was run on the
Dell in these passes.

Findings from the last slices:

- A packed result whose field is -1 (`bg_cell_kind`'s `bg`)
  must not be OR-packed: `-1 | anything == -1`, so the field
  is packed as `bg + 1` and unpacked with `- 1`.
- A packed negative action (`bk_recv_frame`) decodes with an
  `int16_t` cast of the low word; the high word is the count.
- `cs_trim` keeps a complete multi-byte sequence at the end
  of the prefix: only an incomplete tail is dropped.
- The push gate's `Design: none (...)` waiver must be on one
  line ending in `)`; a wrapped Design line does not match.
- After changing GUI sources, `blood/aros.sh`'s c-parser
  byte-compare needs a fresh `make aros-dell` first.
- The AROS `ocworker` build is plain (no `OC_BLOOD`), so the
  C fallbacks remain there; only the host `BLOOD=1` build
  uses `bk`.

Remaining C is OS-bound by design: `ocore/src/oc_sys.c`
(tasks, locks, waits), `oc_aros_tls.c` / `oc_aros_crash.c`,
the curl transport, OpenSSL Noise, and the MUI event/pump
code in `app/aros/opencode.c`. The host-only `h2/*` harness
is not shipped and still has pure halves (`h2_rel_safe`,
`quote`).
