# The oc_call error decision in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/br.blood` gains `call_error`, the error decision of `oc_call` in `ocore/src/oc_rt.c`: a non-2xx reply is `ERR_STATUS`, or `ERR_DECLARED` with the `_tag` when it is a string, plus the `message` when it is a string. The transport send stays in C.

Tests cover declared, plain and missing bodies. `cd blood && blood test` passes (98 tests), `blood check` is clean on `br.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `edec849`.
