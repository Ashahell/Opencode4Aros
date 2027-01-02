# The local settings document in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bo.blood` ports the document operations of `ocore/src/oc_local.c` over `bj.Doc` instead of jansson: load normalization (a fresh `{"servers": []}` when the text is unreadable or not an object, `servers` made an array when missing or not one), server add/replace/remove, picks, and the POSIX path rule (`$OC_LOCAL_DIR`, else `$XDG_CONFIG_HOME/opencode-aros`, else `$HOME/.config/opencode-aros`, with an empty value counting as unset). The file load/save (atomic write, `ENV:` mirror) stays in C until the app logic is in Blood too, as with `bt` and `bf`, because a `bj.Doc` cannot be kept by C.

Tests mirror `tests/net/test_core.c`'s `oc_local` scenario: set `home` and `lab`, replace `home`, set and overwrite picks, then check the document text, lookup, and removal. `cd blood && blood test` passes (53 tests), `blood check` is clean on `bo.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `901eb68`.
