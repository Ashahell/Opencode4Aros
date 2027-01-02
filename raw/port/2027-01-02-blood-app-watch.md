# The watch_session alert decision in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bz.blood` gains `watch()`, the decision half of `watch_session` in `app/oc_app.c`: a run that ended (TOUCH_STATUS, was running, no longer), a new permission (TOUCH_PERMS, count grew; text from the last request via `bv.permission`), and a new pending form (TOUCH_FORMS). The first look is quiet until `alert_from`, and the remembered `[run, perms, forms]` triple is returned for the next look. Alert recording (title lookup, 16-deep cap) stays in C.

Tests cover each alert kind, the quiet suppression, and the count-grew rules. `cd blood && blood test` passes (85 tests), `blood check` is clean on `bz.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `f329882`.
