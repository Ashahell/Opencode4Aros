# The update pure halves in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bu.blood` ports the pure halves of `ocore/src/oc_update.c`: settings (`oc_update_cfg_set` with defaults), `oc_update_feed_url` ({channel}/{target} substitution), `oc_update_parse` over `bj.Doc` (required/optional fields, size bound, 128-hex sha512 and sig decoding), `oc_version_cmp` (suffix before release), `oc_update_host_check`, `safe_rel`, `crc16`, and the `le16`/`le32` reads. File I/O, downloads, the signed message, and verification (SHA-512 / Ed25519) stay in C.

Tests mirror `tests/unit/test_update.c`'s `versions` case and the feed-parse checks. `cd blood && blood test` passes (78 tests), `blood check` is clean on `bu.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `198333e`.
