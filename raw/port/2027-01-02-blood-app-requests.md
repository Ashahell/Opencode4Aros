# The oc_app request builders in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/by.blood` ports the request-building pure halves of `app/oc_app.c`: `session_path`, `model_ref` (split at the first `/`), `create_body` (title/agent/model/location only when set), `file_url`, the `@path` scan and `prompt_body` (picked paths as `file://` attachments, attached nodes kept as-is), the diff-turn and diff-working query URLs, the info-parts table and its location/worktree URLs, and the revert body. Bodies are built over `bj.Doc`; URLs use `br` escaping. Enqueue, the network task and app state stay in C.

Tests check the C's edge cases: empty model sides, `@name` followed by punctuation or end, `file://` separator rules, and query escaping. `cd blood && blood test` passes (82 tests), `blood check` is clean on `by.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `fe559e4`.
