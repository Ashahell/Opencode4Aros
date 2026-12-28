# Harness² on AROS

> Sources: google-research/harness2 checkout 1cfe254, 2026-12-03, with the fixes up to 6868817 listed under Upstream updates; project work log, 2026-12-03 and 2026-12-10
> Raw: [Harness² source survey](../../raw/harness2/2026-12-03-harness2-source-survey.md); [Phase 4 log](../../raw/port/2026-12-03-phase4-log.md); [H2 substrate log](../../raw/harness2/2026-12-03-h2-substrate-log.md); [H3 proposer log](../../raw/harness2/2026-12-03-h3-proposer-log.md); [H4 recursion log](../../raw/harness2/2026-12-03-h4-recursion-log.md); [H5 completion log](../../raw/harness2/2026-12-10-h5-completion-log.md)
> Updated: 2026-12-28

## Summary

Harness² (google-research/harness2) improves an agent's harness, not its model: it proposes edits to eight components (system prompt, guardrails, memory, tool guidance, subagents, skills, scripts, plugins), probes them on the same task and composes a better harness, then keeps lessons for the next task. It is Python using only the standard library, and it does its model work through agent sessions (OpenCode or the Claude CLI), so on AROS it can be C on top of our OpenCode client: every proposer, composer and executor session becomes an OpenCode session on a server.

## How the port maps

| Harness² part | AROS port |
|---|---|
| `core/tree.py` (c1..c8 tree) | `h2/h2_tree.c` — done, checked against the Python original |
| `substrate/opencode.py` and the JobBench OpenCode render (materialise, execute, read trajectory) | `h2/h2_oc.c` and `h2/h2run.c` — done: the tree is rendered (AGENTS.md, `.opencode/skills`, `.opencode/agent`, `scripts`, `.opencode/plugin`), written into a server workspace with `/api/experimental/fs/write`, run as an OpenCode session, and the session's messages are rendered in the shared trajectory grammar |
| `core/proposer.py` (improver sessions) | `h2/h2_proposer.c` — done: context, MISSION.md and opencode.json written into a fresh server workspace, a session located there, `output/answer.md` or the final text, the edited harness harvested; local audit and cache |
| `core/prompts.py`, `context.py`, `ledger.py`, recursion's `_run_stage` | `h2/h2_prompts.c` (text generated verbatim into `h2_prompts_text.c`), `h2/h2_context.c`, `h2/h2_ledger.c`, `h2/h2_stage.c` — done (adapt pack), with candidate pools and `harness.diff` (`h2/h2_diff.c`, a port of difflib's unified_diff) |
| `core/recursion.py` sequential and parallel modes, `selection.py`, `judge.py`, the per-task part of `schedule.py` | `h2/h2_seq.c` (sequential) and `h2/h2_par.c` (parallel), `h2/h2_select.c`, `h2/h2seq.c` and `h2/h2par.c` — done (H4/H5); `h2/h2_lib.c` (improvement-harness library) and `h2/h2_report.c` (reports) complete H5 |
| `benchmarks/` (JobBench, LAB, WorkBuddy-Bench) | stay on a host: their tasks run in containers. AROS has a small local benchmark of its own, `h2/h2_lbench.c` with `tools/h2/lbench/` (tasks with check commands) |
| Codex substrate | not ported |

## Differences

- No Python on AROS: script files in a harness are not compiled during validation; they still run where the agent runs (the server).
- Regular expressions are matched by hand in C; the golden test covers the cases the original checks.
- Lengths are counted in characters, as in Python.
- The trajectory comes from the session's messages, not from `opencode run --format json` events; `h2_render_messages` emits the same tags. A run that ends with an idle outcome other than "succeeded" adds an [ERROR] line.
- AROS printf drops the sign of negative zero; the `json.dumps` float port takes the sign first.
- Proposer workspaces live on the server's machine and must sit outside any git repository: OpenCode treats every file inside the location's project as internal, so a session could read a sibling workspace. The proposer checks GET /api/location and refuses such a workspace.
- The step limit and the external_directory permission go into the workspace's opencode.json; the "tts" prompt pack and the Claude CLI channel are not ported.
- Stages and rollouts of a round run one after another, not on two threads; the ledger records them in the order the Python does.
- Selection has no rendered assets and no trajectory fallback for tasks without a file deliverable; adoption reflection (`reflect_adoption` / `_distil`, cue/lesson/evidence/confidence) is part of the H5 library and report modules (`h2/h2_lib.c`, `h2/h2_report.c`, `h2/h2_select.c`).
- The local benchmark judges by running each check command in a shell located in the run's workspace, through `POST /api/session/{id}/shell`; the shell message carries the exit status. Rollouts get the same permission fence as the reference substrate (only their own workspace). A rollout is cached by run id only when it delivered, so a run refused by the provider is retried.

## Upstream updates

Checked on 2026-12-28 against 6868817, 18 commits after 1cfe254.

| Upstream | What it fixes | Here |
|---|---|---|
| aa02dbcd (#33) | a retry after off-surface files lost the allowed edits | `h2/h2_stage.c` |
| e9db57b1 (#13) | a session that ended in an error could still count as a proposal and be cached | `h2/h2_proposer.c`; an error the session recovered from does not count |
| 36608f0f (#110) | a proposer that never ran looked like an ordinary fallback | `execution_failed` per stage and a line in `errors`, `ok` false in mode.json; the finals can still be selected |
| 0a40ff88 (#76) | a cached rollout was reused after its task changed | `h2/h2_lbench.c`: a digest of prompt, setup, model, source and harness (`inputs`); records without one are reused |
| 68688175 (#122) | the trajectory did not say that a run was cut off | an [ERROR] line when the time runs out; other bad endings already had one |
| f1417de2 (#112) | attempts shared temporary files | `tools/h2/h2isolate.sh`, run by h2seq and h2par (`isolate=PATH`) around each rollout: other workspaces closed, shared temporary directories emptied. Not a wall: the same user can undo it, and the server's database holds every session |
| 742d48f3 (#37) | provider keys reached the agent's environment | nothing to do: `h2sandbox.sh` starts from an empty environment |

The other 11 commits change Google's own benchmarks, setup files or resume of summaries, which are not ported.

In the kept workspaces of 13 learning runs, one attempt had copied a source file from an earlier attempt's workspace (c1 of `draw_tables`, 26 December).

Test: `tests/tools/h2seq_test.py` runs h2seq against a stand-in server.

## Status

Golden checks pass on the host, QEMU and the Dell: tree 56, substrate 42, prompts 70, ledger and context 106, selection, diff and pools 197, library 27, reports 4. `h2run` ran a task with a staged tree from all three. `h2prop` ran a proposer stage from all three: on evidence of two runs that skipped the helper script, the sessions edited the harness and the edits passed validation.

`h2seq` ran the sequential mode at k=2 end to end from QEMU on the ledger task: six stages edited the harness, eight rollouts delivered, the selector chose c2, and the judge gave it 3/3 (ledger R=8 P=6). `h2par` builds and runs the parallel mode the same way (2k INV/DOM proposals over the shared base evidence, their rollouts, then k AGG compositions over the candidate pool); H5 golden checks cover the library (add/forget/retain, INDEX.md, stored trees) and the reports (summaries, render, k=1 noise floor, mixed-units and fell-back warnings). The host and Dell sequential runs ran through as well, but the server's free model reached its usage limit partway, so their later stages fell back. The Dell's run ended with no final to choose. The fallback paths behaved as in the Python. The bases already pass every check on these two tasks, so these runs show the loop works, not that it improves anything. H5 complete (parallel mode, improvement-harness library, reports).

Live host test (2026-12-10): h2seq ran end to end against a real opencode serve on the wordfreq task, k=1. The base1 rollout delivered (3/3). The free model was slow and every model call timed out (300s), so INV/DOM/c1 stages fell back, rollouts delivered nothing, selection failed gracefully ("no candidate produced an artifact"), the judge reported "not graded, base1 3/3", and the ledger recorded R=4 P=3 — exactly the fallback behaviour seen in Python. The run wrote mode.json, selection.json, judge.json and harnesses/c1/. During the first run (300s timeouts) h2seq segfaulted in h2_mode_dict inside json_pack: the format string used "s:n" (JSON null, consumes no argument) while passing m->similarity (a json_t*) as its value, shifting every subsequent pack argument so json_pack interpreted json_t* objects as string keys. Fixed by changing "s:n" to "s:o". Re-ran with shorter timeouts (psecs=60/secs=60): completed cleanly with no crash.

## See Also

- [Phase 4 Desktop Parity](phase4-parity.md)
- [C Client Design](c-client-design.md)
