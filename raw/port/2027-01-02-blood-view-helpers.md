# The store-free view helpers in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` ports the store-free pure helpers of `app/oc_view.c` over `bj.Doc` and `br`: count formatting (`999`, `1.2K`, `2.5M`, ties to even as printf does), text and ``` block rendering (blank-line termination, fence prefixing, "more lines" notes), tool summaries (known input keys first, then any string member), session and used choices, history (last `max`, skipping repeats and empties), and location path handling (`below`, `location_resolve` with `.`/`..` normalisation). The store-backed rows and pickers stay in C until the app logic is in Blood too.

Tests mirror `tests/unit/test_view.c`'s `misc`, `used_choice`, `history` and `locations` cases. `cd blood && blood test` passes (61 tests), `blood check` is clean on `bv.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `700afc5`.
