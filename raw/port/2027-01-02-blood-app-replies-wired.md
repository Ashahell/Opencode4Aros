# The oc_app reply decisions wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bb.blood` now exports the reply decisions over byte cores
(`bb_kind_name`, `bb_ok`, `bb_reply_error`, `bb_def_model`,
`bb_server_version`, `bb_info_data`, `bb_projects_entry`), size-first
like `bw_url`; `bb_info_data` returns -2 for unparseable JSON and -1
for valid JSON with neither an array nor `data`. `blood/glue_app.c`
presents them as `app_reply_ok`, `app_kind_name`, `app_reply_error`,
`app_def_model`, `app_server_version`, `app_info_data` and
`app_projects_entry`, and `done()` in `app/oc_app.c` calls those
under `OC_BLOOD` (the plain C build keeps equivalent static
helpers). The `reply_error` port now tracks whether a `"message"`
string was present, so an empty message still gets the colon, as
the C `snprintf` does.

`blood test` 107 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
