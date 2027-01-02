# The store-backed rows and pickers in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` gained the store-backed half of `app/oc_view.c` over `bt.Store`: `oc_view_rows_at` (store sessions first, then listed-only ones, newest first, with child counts, project and directory filters, and the total past `max`), `oc_view_agents`, `oc_view_models`, `oc_view_projects`, `oc_view_project_dir`, `oc_view_locations` (root, sandboxes, session directories), `oc_view_commands`, and `oc_view_parse_command`. The drawing and app logic stay in C.

Tests mirror `tests/unit/test_view.c`'s `rows`, `pickers`, and `locations` cases, feeding `bt.Store` with the same `session.created` events and catalog replies. `cd blood && blood test` passes (73 tests), `blood check` is clean on `bv.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `bfa0808`.
