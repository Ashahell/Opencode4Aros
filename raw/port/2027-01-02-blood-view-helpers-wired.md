# The oc_view JSON-subtree helpers wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` now exports the JSON-subtree helpers over byte
cores (`bv_count`, `bv_status`, `bv_permission`, `bv_pending`,
`bv_last_reply`, `bv_tool`, `bv_tool_summary`, `bv_session_choice`,
`bv_used_choice`, `bv_location_resolve`, `bv_mcp`, `bv_providers`,
`bv_plugins`, `bv_vcs_files`, `bv_integrations`, `bv_worktrees`,
`bv_vcs`, `bv_usage`, `bv_integration_credential`,
`bv_integration_takes_key`), size-first like `bw_url`; item lists
come back packed with their total so the glue can cap at `max`
exactly like the C `put_item`. `blood/glue_view.c` presents them
with the `oc_view_*` signatures (json_dumps in, copy back),
`app/oc_view.c` leaves the twenty functions out under `OC_BLOOD`,
and `blood/aros.sh` links `glue_view.o` into the AROS Blood build.
Store-backed helpers (rows, pickers, tab label, transcript) stay
in C. The glue escapes bare JSON strings itself because
`json_dumps` returns NULL for a bare string on this system's
jansson.

`blood test` 109 pass; `make BLOOD=1 test` and `make test` pass.
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR) after `make aros-dell`. Not run on the Dell yet.
