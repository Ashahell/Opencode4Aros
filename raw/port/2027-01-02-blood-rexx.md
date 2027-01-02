# The ARexx dispatch decision in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bx.blood` ports the decision half of `app/oc_rexx.c`: the command table (`oc_rexx_cmds`), `oc_rexx_fits`, and `decide` — which command runs and what it answers, over `bt.Store` and the listed map. PROMPT/NEWSESSION/ABORT/OPEN return an action for the C runner to execute (its return maps to OK or ERROR); GETSTATUS formats connection/running/selected; LASTREPLY answers with `bv.last_reply`. Case-insensitive names, empty-arg and unknown-session errors, and the no-selection warnings match the C.

Tests feed `bt.Store` with the same events the C logic reads and check every decision. `cd blood && blood test` passes (79 tests), `blood check` is clean on `bx.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `470f792`.
