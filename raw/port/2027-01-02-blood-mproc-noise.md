# The oc_mproc and oc_noise pure halves in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bp.blood` ports the pure halves of `ocore/src/oc_mproc.c`: `oc_mproc_cmdline` (Shell quoting, the `shell -c` fast path), the `oc_mproc_output` run slicing, `signame`, and `oc_mproc_code`. `blood/bq.blood` ports the pure byte halves of `ocore/src/oc_noise.c`: `nonce96`, `proof_msg`, `ct_eq`, `valid_name`, and the rekey cadence. Process starting, pipes and waiting stay in C; the Noise handshake, X25519, AES-GCM and Ed25519 stay in C (OpenSSL).

Tests mirror `tests/unit/test_mproc.c`'s quoting case and the C's byte layouts. `cd blood && blood test` passes (90 tests), `blood check` is clean on both modules; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `619d10f` (bp) and `ea71d69` (bq).
