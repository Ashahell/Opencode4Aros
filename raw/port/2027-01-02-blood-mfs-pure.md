# The pure half of oc_mfs in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bm.blood` ports the pure half of `ocore/src/oc_mfs.c`: path normalization (`/a/./b/../c` -> `/a/c`, no escape above the root), POSIX <-> native mapping (`~` from a home path, AROS volumes as `VOL:rest`, the root having no AROS name, colons in a volume refused), `join` and `base_name`, and base64 (standard alphabet, padded) via `std.enc`. The file calls stay in C (POSIX/OpenSSL).

Tests mirror `tests/unit/test_mfs.c`'s mapping and base64 cases, plus `join`/`base_name`. `cd blood && blood test` passes (69 tests), `blood check` is clean on `bm.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `5a743d7`.
