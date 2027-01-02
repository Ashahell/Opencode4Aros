# The oc_mfs pure functions wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

Wiring `blood/bm.blood` into the app build: `bm_native`, `bm_posix`, `bm_b64_encode` and `bm_b64_decode` exports (byte in, length out, size-first), `blood/glue_mfs.c` presenting the four C functions with the lock and trap check, and the C left out under `OC_BLOOD` (normalize included). The file calls (`oc_mfs_call`) stay in C. `test_mfs`, `test_mproc` and `ocworker` now link the glue under `BLOOD=1`, as does `replay_mfs`.

Verification: `cd blood && blood test bm` passes (6 tests); `make BLOOD=1 test` and `make test` both pass. Committed on branch `blood` as `a0b73d8`.
