# oc_form's rules wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bf.blood` now exports `bf_defaults`, `bf_shown`, `bf_check`,
`bf_reply` and `bf_parse` over JSON bytes, size-first. `bf_check`
returns 0 when the answer passes and `-len` with the error text
when it fails. `blood/glue_form.c` presents the `oc_form_*`
functions; `oc_form_parse`'s scalar result is loaded through a
`[value]` wrapper because `json_loadb` rejects a bare scalar on
this system's jansson, as `json_dumps` rejects a bare string.
`app/oc_form.c` leaves all five functions out under `OC_BLOOD`,
and `blood/aros.sh` links `glue_form.o` into the AROS Blood build.

`blood test` 119 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
