# The status panel in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` gained the pure status-panel helpers of `app/oc_view.c` over `bj.Doc`: `oc_view_mcp`, `oc_view_providers`, `oc_view_plugins` (built-in summary folding), `oc_view_vcs_files`, `oc_view_vcs`, `oc_view_usage` (Go windows and budgets), `oc_view_integration_credential`, `oc_view_integration_takes_key`, `oc_view_integrations` (connected, then popular, then the rest), and `oc_view_worktrees`. Items are returned as `(id, label)` pairs capped at `max`, as `put_item` does. The store-backed rows and pickers stay in C.

Tests mirror `tests/unit/test_view.c`'s `status_panel` case. `cd blood && blood test` passes (70 tests), `blood check` is clean on `bv.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `8a90ab0`.
