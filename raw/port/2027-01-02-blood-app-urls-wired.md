# The oc_app request builders wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/by.blood` now exports the pure string builders over byte cores
(`by_session_path`, `by_file_url`, `by_diff_turn_url`,
`by_diff_working_url`, `by_info_url`, `by_location_url`,
`by_worktree_url`, `by_relist_url`, `by_mcp_url`, `by_list_dir_url`,
`by_read_file_url`, `by_permit_url`, `by_permit_ok`, `by_model_ref`),
size-first like `bw_url`. `blood/glue_app.c` presents them with the C
signatures; `app/oc_app.c` leaves `session_path`, `file_url`,
`model_ref` and the URL builders out under `OC_BLOOD` and calls the
glue helpers instead. The JSON body builders (`create_body`,
`prompt_body`, `revert_body`, `agent_body`) stay in C for now: they
return `json_t *` and need a `bj.Doc` the C side cannot keep.

`blood test` 107 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
