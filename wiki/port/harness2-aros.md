# Harness² on AROS

> Sources: google-research/harness2 checkout 1cfe254, 2026-12-03; project work log, 2026-12-03
> Raw: [Harness² source survey](../../raw/harness2/2026-12-03-harness2-source-survey.md); [Phase 4 log](../../raw/port/2026-12-03-phase4-log.md); [H2 substrate log](../../raw/harness2/2026-12-03-h2-substrate-log.md)
> Updated: 2026-12-03

## Summary

Harness² (google-research/harness2) improves an agent's harness, not its model: it proposes edits to eight components (system prompt, guardrails, memory, tool guidance, subagents, skills, scripts, plugins), probes them on the same task and composes a better harness, then keeps lessons for the next task. It is Python using only the standard library, and it does its model work through agent sessions (OpenCode or the Claude CLI), so on AROS it can be C on top of our OpenCode client: every proposer, composer and executor session becomes an OpenCode session on a server.

## How the port maps

| Harness² part | AROS port |
|---|---|
| `core/tree.py` (c1..c8 tree) | `h2/h2_tree.c` — done, checked against the Python original |
| `substrate/opencode.py` and the JobBench OpenCode render (materialise, execute, read trajectory) | `h2/h2_oc.c` and `h2/h2run.c` — done: the tree is rendered (AGENTS.md, `.opencode/skills`, `.opencode/agent`, `scripts`, `.opencode/plugin`), written into a server workspace with `/api/experimental/fs/write`, run as an OpenCode session, and the session's messages are rendered in the shared trajectory grammar |
| `core/proposer.py` (improver sessions) | OpenCode sessions with the context tree written to their workspace; read `output/answer.md` or the final message |
| `core/recursion.py`, `schedule.py`, `selection.py`, `ledger.py`, `judge.py`, `context.py`, `prompts.py` | C ports of the same flow; prompts kept verbatim as data |
| `benchmarks/` (JobBench, LAB, WorkBuddy-Bench) | stay on a host: their tasks run in containers. AROS gets a small local benchmark of its own (tasks with a check command) |
| Codex substrate | not ported |

## Differences

- No Python on AROS: script files in a harness are not compiled during validation; they still run where the agent runs (the server).
- Regular expressions are matched by hand in C; the golden test covers the cases the original checks.
- Lengths are counted in characters, as in Python.
- The trajectory comes from the session's messages, not from `opencode run --format json` events; `h2_render_messages` emits the same tags. A run that ends with an idle outcome other than "succeeded" adds an [ERROR] line.
- AROS printf drops the sign of negative zero; the `json.dumps` float port takes the sign first.

## Status

The tree module passes 56 golden checks and the substrate 42 on the host, QEMU and the Dell. `h2run` ran a task with a staged tree from all three: the agent loaded the staged skill, ran the staged script and followed AGENTS.md. Next: the proposer, context tree and ledger (H3), then one recursion mode end to end on AROS (H4).

## See Also

- [Phase 4 Desktop Parity](phase4-parity.md)
- [C Client Design](c-client-design.md)
