# The OCUpdate CLI decisions in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/ba.blood` ports the CLI decision halves of `app/ocupdate.c`: `parse_args` (keys lowercased, `dir`/`host` separated from settings for `oc_update_cfg_set`, case-insensitive `WAIT`/`RUN`, first bare word is the command, a second bare word is an error, no command is a usage error), `valid_cmd` (STATUS/CHECK/FETCH/APPLY/ROLLBACK, case-insensitive), `start_cmd` (the quoted `"<dir>OpenCode"` with the separator rule), and `host_word`. Network, update work and process starting stay in C.

Tests mirror the C's argument shapes. `cd blood && blood test` passes (92 tests), `blood check` is clean on `ba.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `87c6384`.
