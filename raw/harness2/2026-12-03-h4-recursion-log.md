# H4 work log: sequential recursion, selection and judge

> Source: project work log (this repository), 2026-12-03
> Collected: 2026-12-03
> Published: 2026-12-03

## What was ported

- `h2/h2_diff.c`: difflib `SequenceMatcher` (isjunk=None, autojunk) + `get_grouped_opcodes` + `unified_diff`, with `str.splitlines(keepends=True)` line breaks, for a pool candidate's `harness.diff`.
- `h2/h2_context.c`: candidate pools, `pool/<label>/{harness/, harness.diff, rollout.md, produced.md}` and the layout line `context/pool/ ... N candidates, each with its harness and its rollout`.
- `h2/h2_select.c`: `assign_ids` (sha1 seed, CPython `random.Random` MT19937 shuffle), `_anon_id`, the ```` ```choice ```` and `<why>` parsing, `_render_pool`, candidate files with their header, the selector mission, `_fallback`, `trivial_selection`, the selection.json record. Split as prepare / session / finish so the golden test drives it without a server. Not ported: rendered assets, the trajectory fallback for state deliverables, `reflect_adoption` / `_distil` (library, H5).
- `h2/h2_seq.c`: `run_sequential`: k rounds of inv<t>, dom<t> (round_t when k > 1, pool = history), their rollouts, c<t> composition (aggregate k=1 or compose_round), finals c1..ck, ledger identity. Stages run one after another.
- `h2/h2_lbench.c`: a local benchmark adapter. A task is a prompt, source files, the deliverable file, and check commands. A rollout writes the rendered harness, the sources and an opencode.json with the reference permission fence (external_directory: deny all but the workspace, as `substrate/opencode.py` run_env does) into a fresh workspace on the server, runs one session and reads the deliverable. The judge runs each check in a shell located in the workspace through `POST /api/session/{id}/shell` (the shell message carries `status: exited` and `exit`). Only delivered rollouts are cached by run id.
- `h2/h2seq.c`: per task: base1..basek (run ids `local-oc-agg{k}/<task>/base<i>`, as schedule.run_task names them), the sequential mode (`local-oc-seq{k}`), selection among c1..ck (trivial at k=1), the judge on the chosen run and, as a reference the method never sees, on the bases.
- `tools/h2/lbench/`: bench.json with two tasks (wordfreq: three most frequent words; ledger: sum of the north rows, total 1487.44), three checks each; base harness = one systemprompt.md.

## Golden checks

`tools/h2/golden_select.py` -> `tests/fixtures-h2/h2_select_golden.json`: 9 edge-case, 40 small random and 6 large random diffs (CRLF, \v, \f, \x1c, \x85, U+2028/9, no trailing newline, autojunk at >= 200 lines), anon ids, assign_ids (including 30 labels and an empty pool), choice parsing, nine run_selection scenarios against a fake proposer (pick, bad id, no block, proposer error, mixed pool with no base, dropped candidates, empty pool, sources with an answer-key path, grader verdict in a candidate), and three pool contexts.

- Host: `PASS h2_select: 197 checks, 0 failure(s)`, h2_core 106 still pass.
- QEMU and Dell: `PASS h2_select: 197 checks, 0 failure(s)`, `PASS h2_core: 106 checks, 0 failure(s)`.
- `make aros`, `make aros-dell`: `PASS gates: 18 file(s), r12=0, libpthread absent`.

## Live runs (k=2, server default model)

| Run | Task | Result |
|---|---|---|
| QEMU (via bridge) | ledger | all 6 stages edited the harness, 8 rollouts delivered; selector chose c2 (reason: both correct, 1487.44, one without a trailing newline); judge c2 3/3, base1 3/3, base2 3/3; ledger R=8 P=6; 931594 ms |
| Host (ASAN) | wordfreq | round 1 edited (a `wordfreq` skill with a script appeared); then the provider answered "Free usage limit reached" — inv2/dom2 rollouts delivered nothing, c2 fell back, the selector session failed and the fallback chose c1; judge c1 3/3; no sanitizer report |
| Dell | wordfreq | inv1 kept the base; every later session hit the same usage limit; all stages fell back, no final delivered, selection "no candidate produced an artifact", judge not graded; bases 3/3 |

Both base runs already pass every check on these tasks, so the runs show the loop working, not an improvement.

## Fixes during H4

- A rollout record was cached when the session ran but delivered nothing (quota); a rerun would have reused it. Only delivered runs are cached now.
