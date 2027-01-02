# The tab label in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` gained `oc_view_tab_label` over `bt.Store`: `! ` when a permission or pending form waits, `* ` when running, the session title (from the store or the listed map) with the untitled fallback, cut at `max_chars` characters on a UTF-8 boundary with `...` when cut. The C has no test for it; the Blood test feeds `session.created`, `session.execution.started`, `permission.asked`, and `form.created` events and checks the marks and the multi-byte cut.

`cd blood && blood test` passes (74 tests), `blood check` is clean on `bv.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `75c2052`.
