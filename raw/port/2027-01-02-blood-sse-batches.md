# The SSE batches and connection policy in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/be.blood` ports the non-parser half of `ocore/src/oc_sse.c`: `oc_event_merge` (delta merging over `bj.Doc` instead of jansson), the bounded batch queue (`oc_evq`: push with merge-on-append, flush with overflow, pop, clear), and the connection policy (`oc_conn`: poll/opened/activity/connected/closed/deadline on a fake clock). The byte parser stays in `bs` (via `glue_sse.c`); the network task stays in C.

Tests mirror `tests/unit/test_sse.c`'s `batches` and `policy` cases, including merged counts, the batch limit overflow, and the reconnect-delay/skip-delay sequence. `cd blood && blood test` passes (74 tests), `blood check` is clean on `be.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `bc7b6dc`.
