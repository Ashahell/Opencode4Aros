# OCUpdate's argument parsing wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/ba.blood` now exports `ba_parse_args`: the whole argument
loop over a packed argv, size-first, returning flags, command,
dir, host, settings and the failure message in one packed
buffer. `blood/glue_update.c` presents `oc_update_parse_args`,
which applies settings through `oc_update_cfg_set` (the Blood
version under `OC_BLOOD`) and prints the same `OCUpdate: ...`
failures the C loop did; `app/ocupdate.c`'s `main` calls it under
`OC_BLOOD` and prints the usage line when no command was given.

`blood test` 115 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
