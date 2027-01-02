# The remaining pure status helpers in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` gained the remaining pure, store-free helpers of `app/oc_view.c`: `oc_view_status` (token counts via `count`, cost at four decimals, `, running` suffix), `oc_view_permission` (`action: a.c, b.c`), `oc_view_pending` (the `## Queued` list, first line only, with a file-count note), and `oc_view_last_reply` (text parts of assistant messages after the last user message, joined by newlines). The transcript builder (with its toggle/anchor state) stays in C.

Tests mirror `tests/unit/test_view.c`'s `misc`, pending, and `last_reply` cases. `cd blood && blood test` passes (64 tests), `blood check` is clean on `bv.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `884fadd`.
