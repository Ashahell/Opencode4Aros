# oc_app done() decisions wired, 2027-01-02

Two decisions of `app/oc_app.c` are now in `blood/by.blood` and
wired through `glue_app.c` under `OC_BLOOD`: `done_quiet` (a
failed default-model or server-version request is not noticed)
and `done_gen` (which generation counter a request kind stamps).
The reply handling, JSON parsing and state updates stay in C.

Verified: `blood test` 140 pass, `make BLOOD=1 test` and
`make test` pass, `blood/aros.sh aros-x86_64-dell` PASS (7
programs, `aros_lint` 0 ERR). Nothing was run on the Dell in this
pass. Next: `worker/ocworker.c` decisions, then the Zune GUI.
