# The remaining oc_app request decisions in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/by.blood` gains the remaining request decisions of `app/oc_app.c`: the permission decision check, URL and body (`permit_decision_ok`, `permit_url`, `permit_body`), the session-list `relist_url` (location wins over project), `mcp_url` (connect/disconnect), `list_dir_url`, `read_file_url` (reusing `file_url` escaping), `agent_body`, and `last_turn` over `bj.Doc`. Enqueue stays in C.

Tests check decision values, URL escaping and ordering, and the last-user-message scan. `cd blood && blood test` passes (86 tests), `blood check` is clean on `by.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `469fd51`.
