# oc_view_anchor_at wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` now exports `bv_anchor_at` (packed anchor triples
in, the tool id out, `-1` when the line is not inside any anchor).
`blood/glue_view.c` presents `oc_view_anchor_at` over a static
buffer; `app/oc_view.c` leaves it out under `OC_BLOOD`.
`blood/aros.sh` checks `oc_view_anchor_at` and `bv_anchor_at` in
every program.

`blood test` 116 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
