# Dell testing: AROS suite, prompt test, Blood programs

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

The Dell E6320 (agent `e6320`, Kickstart 51.51) was back after the agent had been
disconnected since 2027-01-01 23:56. All runs below went through the spike server
on the host (`build/dellvm/spool`, port 9292).

- `make aros-dell` passes. `LANE=dell ci/aros-test.sh`: 7/7 programs (rt 1016,
  golden 32, noise, replay 302, store 28, sse 134, big 15 checks). The script
  needed two fixes first: the Dell spool is `build/dellvm/spool`, not
  `/tmp/spike_spool_laptop`, and the `--chunked-put` flag no longer exists
  (puts chunk on the bulk channel by themselves).
- Prompt test: `tests/live/test_app.c` built by hand for the Dell SDK
  (`-Dmkdtemp=mktemp`, `aros_lint` 0 ERR) against a throwaway host
  `opencode serve` 2.7.0. On the host, against a fresh server: 147/147 checks.
  On the Dell (fresh server, `Stack 1048576`): 133/147. All 14 failures are in
  the `@file` and worktree sections, which need the client and the server on
  one disk (the Dell cannot write the server's `/tmp` path or run `git` there);
  connect, prompt, transcript, abort, ARexx, tabs, location and pair-code
  checks all pass. The installed 1.0.5 GUI window was not re-driven.
- Blood: `blood/aros.sh aros-x86_64-dell` in the `blood` checkout passes
  (7 programs, `aros_lint` 0 ERR), after wiring `glue_conn.c` into it
  (`oc_conn_*` now comes from Blood, not the C `ref.o`). On the Dell:
  `locktest` PASS (diff 183590 calls, sse 1683, highest inside 1), Blood
  `oclive` PASS (5 checks, ws 5/5) and C `oclive` PASS (3 checks, ws 3/3).
  `lh5test` is build-only on the Dell: it needs the host `lh5enc` encoder.

Not run: the installed 1.0.5 GUI window prompt, in-app update, ROLLBACK and a
reboot after the 1.0.5 update (as recorded on 2027-01-01).
