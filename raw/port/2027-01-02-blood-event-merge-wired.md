# oc_event_merge wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/be.blood` now exports `be_merge`: folds a delta event into
the previous one when both are deltas of the same part, returning
the new `prev` JSON size-first (1 when merged, 0 when not).
`blood/glue_sse.c` presents `oc_event_merge` and replaces `prev`'s
contents in place; `ocore/src/oc_sse.c` leaves it out under
`OC_BLOOD`. The bounded batch queue (`oc_evq_*`) stays in C: it
owns `json_t*` state.

`blood test` 120 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
