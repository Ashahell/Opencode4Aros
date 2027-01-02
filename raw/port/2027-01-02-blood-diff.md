# The unified-patch rows in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bd.blood` ports `app/oc_diff.c`: `oc_diff_parse` (hunk headers, numbered context/additions/deletions, CR stripping, next-file detection on `---`/`+++` pairs, notes) and `oc_diff_text` (plain text as numbered context rows), plus side-by-side pairing of deletion/addition blocks. The drawing stays in C.

Tests mirror `tests/unit/test_diff.c`: the jsdiff-shaped patch, git-style two-file CRLF patch, empty patch, and plain-text numbering. `cd blood && blood test` passes (69 tests), `blood check` is clean on `bd.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `2a3ed8d`.
