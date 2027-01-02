# The oc_update message layout in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bu.blood` gains `join_path` (the `:`/`/` separator rule), `cafile` (configured CA, else `DIR/cacert.pem` when present), and `message` — the `opencode-aros-update/1` k=v layout in the C's field order, refusing any value with CR/LF. The SHA-512 digest of the notes and signature verification stay in C.

Tests check the layout byte for byte and the CR/LF refusal. `cd blood && blood test` passes (97 tests), `blood check` is clean on `bu.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `02638b8`.
