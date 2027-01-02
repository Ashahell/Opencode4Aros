# Blood: store-backed bv rows/pickers/tab label and bx.decide wired

`app/oc_view.c`'s store-backed functions are empty under `-DOC_BLOOD`;
`blood/glue_view.c` provides them over `bv.blood` exports that restore a
`bt.Store` from the snapshot bytes `glue_store` holds, via a new
read-only accessor `ocb_store_state` (`blood/ocb_store.h`, implemented
in `glue_store.c`). The listed session list is parsed into the restored
store's `bj.Doc` in Blood. Exports: `bv_store_rows` (packed rows: u32
total, then id/title, f64 updated LE, running flag, i64 children LE),
`bv_store_agents`/`bv_store_models`/`bv_store_projects`/
`bv_store_commands`/`bv_store_locations` (packed pairs), 
`bv_store_project_dir`, `bv_store_parse_command` (packed pair, -1 when
unknown), `bv_store_tab_label`. `oc_view_rows_at` keeps a pool of
strdup'd id/title strings freed on the next call, as the C's rows
borrow from the store.

`app/oc_rexx.c`'s `oc_rexx_run` is empty under `-DOC_BLOOD`;
`blood/glue_rexx.c` presents it over `bx_decide` (snapshot + listed
JSON + selected + connection + name + arg, packed action/arg/result).
The decision rules are Blood's `bx.decide`; the action (submit, new
session, abort, select) stays in C. `glue_rexx.o` goes only on the
OpenCode link line in `aros.sh` (it references `oc_app_*`, which
OCUpdate/oclive do not link).

Findings: `fill_items`/`oc_view_rows_at` must return the total, not the
filled count, when capped — the C returns the total. `blood test` 128
pass (2 new export tests); `make BLOOD=1 test`, `make test` pass;
`blood/aros.sh aros-x86_64-dell` PASS, `aros_lint` 0 ERR.
