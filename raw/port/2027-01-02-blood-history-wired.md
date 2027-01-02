# oc_view_history_push wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` now exports `bv_history_push` (the whole settings
doc as JSON in and out, size-first). `blood/glue_view.c` presents
`oc_view_history_push` and replaces the doc's contents with the
Blood result in place; `app/oc_view.c` leaves it out under
`OC_BLOOD`.

`blood test` 111 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
