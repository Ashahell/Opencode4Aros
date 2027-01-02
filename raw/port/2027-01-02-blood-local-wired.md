# oc_local's document operations wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bo.blood` now exports `bo_set_server`, `bo_set_pick`,
`bo_remove_server` and `bo_pick` over JSON in/out, size-first.
`blood/glue_local.c` presents the `oc_local_*` functions and
replaces the settings doc's contents in place; `oc_local_pick`
returns a static buffer copy (the C one borrows into the doc).
`oc_local_server` (a borrowed `json_t*` into the doc) and file
load/save stay in C. `blood/aros.sh` rebuilds `oc_local.o` with
`-DOC_BLOOD` and links `glue_local.o` into the AROS Blood build.

`blood test` 117 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
