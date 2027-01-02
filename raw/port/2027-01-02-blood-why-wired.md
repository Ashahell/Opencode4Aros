# oc_why_of wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

Wiring `blood/bc.blood` into the app build: `bc_why_of` export over a byte core (`why_of_b`, with `ci_eq`/`find_sep`), `blood/glue_why.c` presenting `oc_why_of` from the base URL and reply fields, and the C left out under `OC_BLOOD`. The core, net task and store pump stay in C. Wiring caught a port error: `CURLE_URL_MALFORMAT` was 1 in Blood but is 3 in curl.h (1 is unsupported protocol), so `test_connect`'s live cases failed until the constant was fixed.

Verification: `cd blood && blood test bc` passes (2 tests); `make BLOOD=1 test` and `make test` both pass. Committed on branch `blood` as `785ec6f`.
