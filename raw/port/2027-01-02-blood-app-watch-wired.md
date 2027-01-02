# The watch_session alert decision wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bz.blood` now exports `bz_watch`: the alert decision over
the permission array as JSON bytes (the permission text comes from
`bv.permission` inside Blood), returning the alerts and the new
remembered `[run, perms, forms]` packed size-first.
`blood/glue_app.c` presents it as `app_watch`, and
`watch_session` in `app/oc_app.c` uses it under `OC_BLOOD`
(json_dumps of the permission array), falling back to the C
decision on a trap. The plain C build keeps the original code.

`blood test` 108 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
