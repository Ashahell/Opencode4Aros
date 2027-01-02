# The oc_app tab and change classification in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bz.blood` ports the tab and change-classification pure halves of `app/oc_app.c`: `tab_index`, `open_tab` (past 8 tabs the oldest non-selected, non-new tab goes), `tab_next` (wrapping, `None` when empty), `close_tab` (closing the selected tab picks the next one, or none), `pending_forms` over `bj.Doc`, `connection_word`, and `on_change`'s bit classification (the `alerted` flag captures whether the watch step added an alert). The store, alerts and pump stay in C.

Tests cover eviction with the selected tab protected, wrap-around navigation, and each classification rule. `cd blood && blood test` passes (84 tests), `blood check` is clean on `bz.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `c86633d`.
