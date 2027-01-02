# oc_mproc_cmdline wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

Wiring `blood/bp.blood`'s `cmdline` into the app build: `bp_cmdline` export over a u32-LE length-packed argv buffer, `blood/glue_mproc.c` presenting `oc_mproc_cmdline` from the C's json array (non-string elements refused, as in the C), and the C left out under `OC_BLOOD`. Process starting, pipes and waiting stay in C; the struct-internal `oc_mproc_code`/`output`/`signame` decisions stay ported but unglued, since they read the process struct.

Verification: `cd blood && blood test bp` passes (3 tests); `make BLOOD=1 test` and `make test` both pass. Committed on branch `blood` as `eee5f30`.
