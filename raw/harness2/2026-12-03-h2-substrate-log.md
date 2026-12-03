# Harness² H2 work log: the OpenCode substrate in C

> Source: project work log (this repository)
> Collected: 2026-12-03
> Published: 2026-12-03

## What was ported

- `h2/h2_oc.c` ports, from harness2 1cfe254: `compose_agent_body`, `_ensure_mode_subagent` and `render_opencode_tree` (benchmarks/jobbench.py, the "workspace_agents_md" install); `compose_prompt` and `assert_jinja_safe` (substrate/opencode.py, the "home_dir_jinja" template); `render_events` with `_clip` (substrate/opencode.py, the shared trajectory grammar).
- New for the server route: `h2_render_messages` gives the same grammar from GET /api/session/{id}/message. An idle message whose outcome is not "succeeded" adds an [ERROR] line.
- `h2/h2run.c`: reads and validates a tree, writes the rendered files below a server workspace with POST /api/experimental/fs/write, opens a session located there, sends the task, polls the messages until an idle message follows the user message, and writes the trajectory.
- Python behaviour kept: `json.dumps` separators and float repr, `str()` of non-strings as Python repr, truthiness in the `or` chains, `str.strip`/`splitlines` whitespace and line breaks, invalid UTF-8 replaced by U+FFFD, lengths and cuts in code points.

## Tests

- Golden: `tools/h2/golden_oc.py` runs the Python functions on 7 trees, 3 extra template strings, an event stream of 21 lines in 4 truncation settings and 4 `json.dumps` values; `tests/unit/test_h2_oc.c` compares. Result: PASS h2_oc: 42 checks on the host (ASAN), QEMU and the Dell.
- First QEMU run failed one check: `-0.0` printed as `0.0` (AROS printf drops the sign of negative zero). Fixed by taking the sign before formatting.
- `make test`: all host suites pass (rt 1016, replay 302, view 127, h2_tree 56, h2_oc 42 checks).
- Gates: PASS gates: 13 file(s), r12=0, libpthread absent (both `make aros` and `make aros-dell`).

## Live runs

Tree: systemprompt.md ("Always end every reply with the exact word HARNESS-OK"), guardrails.md (load the `greet` skill when greeting), skills/greet/SKILL.md, scripts/count_lines.py; slots {"domain_focus": "software testing"}. Task: "Greet Ada, then tell me how many lines scripts/count_lines.py has (run it on itself)." Server: `opencode serve` on the host, default model.

| Where | Result |
|---|---|
| Host | rc=0; 3 files written (AGENTS.md, scripts/count_lines.py, .opencode/skills/greet/SKILL.md); idle, 6 messages, 1279 trajectory chars |
| QEMU (via 10.0.3.2:4097) | rc=0; 191 always-on chars, 1 skills, 1 scripts; idle, 5 messages, 824 trajectory chars |
| Dell (via 192.168.1.81:4197) | rc=0; idle, 4 messages, 1195 trajectory chars |

In every run the agent loaded the `greet` skill (`[ACTION] skill({"id": "greet"})`), ran the staged script (`[OBSERVATION] 3`) and ended with HARNESS-OK, so OpenCode loaded AGENTS.md and the skill from the staged workspace.
