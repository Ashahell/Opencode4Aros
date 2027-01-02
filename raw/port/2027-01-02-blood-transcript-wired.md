# The transcript builder wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` now exports `bv_transcript`: the rendered text
plus the tool anchors (first/end line and tool id, counted from
the start of the returned string), packed size-first.
`blood/glue_view.c` presents `oc_view_transcript` and
`oc_view_transcript_tools` (the latter appends the anchors as
`[first, end, id]` triples to the caller's array), and
`app/oc_view.c` leaves both out under `OC_BLOOD`. `blood/aros.sh`
checks `oc_view_transcript*` and `bv_transcript` in every program.

`blood test` 110 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
