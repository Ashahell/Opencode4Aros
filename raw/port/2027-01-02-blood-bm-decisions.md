# Blood: oc_mfs file-call decisions wired

`oc_mfs_call`'s dispatch, stat kind, info object, read-range clamping,
errno kind, move target, parent folder, join and base_name are now
decided in `blood/bm.blood` (syscalls and reply building stay in C,
the `bx` pattern). `bm_plan` parses the dumped call, maps the paths
with `native` and picks the op; `bm_kind`/`bm_info`/`bm_read_range`/
`bm_errno_kind`/`bm_move_dest`/`bm_parent`/`bm_join`/`bm_base_name`
cover the rest. The C side keeps dual `mfs_*` helpers with identical
signatures (C versions under `#ifndef OC_BLOOD`, glue versions in
`blood/glue_mfs.c`), and `oc_mfs_call` has a Blood-plan version under
`OC_BLOOD` beside the original. `mfs_plan_t` lives in `oc_mfs.h`
under `#ifdef OC_BLOOD`.

`blood/aros.sh` now compiles `glue_mfs.c` (with `-DOC_BLOOD`) and
`-DOC_BLOOD ocore/src/oc_mfs.c` into the link line, with symbol
checks for `oc_mfs_*`/`oc_b64_*` and the `bm_*` exports.

Verification: `blood test` 132 pass (4 new `bm` tests), `make BLOOD=1
test` and `make test` pass, `blood/aros.sh aros-x86_64-dell` PASS,
`aros_lint` 0 ERR. Nothing was run on the Dell in this pass.
