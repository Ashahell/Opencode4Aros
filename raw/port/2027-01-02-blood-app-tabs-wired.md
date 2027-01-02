# The oc_app tab state wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bz.blood` now exports the tab list over a packed buffer
(`bz_connection_word`, `bz_tab_index`, `bz_open_tab`, `bz_tab_next`,
`bz_close_tab`, `bz_close_next`, `bz_classify`, `bz_pending_forms`),
size-first like `bw_url`. `blood/glue_app.c` presents them as
`app_tab_index`, `app_open_tab`, `app_tab_next`, `app_close_tab`,
`app_connection_word`, `app_classify` and `app_pending_forms`
(json_dumps + parse for the form count), and `app/oc_app.c` uses
those under `OC_BLOOD` for `tab_index`, `pending_forms`,
`oc_app_connection`, `open_tab`, `oc_app_tab_next`,
`oc_app_close_tab` and `on_change`'s bit classification. The
watch_session alert decision stays in C for now: it needs the
permission text from `bv`.

`blood test` 107 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
