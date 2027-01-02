# The oc_app reply handling in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bb.blood` ports the reply-handling pure halves of `app/oc_app.c`: the RQ kind names for failure notes, the ok test (no error and 2xx), `reply_error` formatting (HTTP status with the JSON `message`, `wrong password`, the maybe-arrived note, capped errors, `not sent`), and the body extractions for DEFMODEL (`providerID/id`, name), SERVER (`data.version` or top-level), INFO (array or `data`), and PROJECTS (`directory`, `project.id`). The `done()` state updates stay in C.

Tests cover each error kind and extraction fallback. `cd blood && blood test` passes (95 tests), `blood check` is clean on `bb.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `d06e3c5`.
