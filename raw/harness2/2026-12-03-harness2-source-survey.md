# Harness² source survey (google-research/harness2)

> Source: local checkout of https://github.com/google-research/harness2 (commit 1cfe254 "Fix arXiv link"), README and Python sources
> Collected: 2026-12-03
> Published: Unknown

## What it is (README)

- Title: "Recursive Agent Harnessing for an Open World". Paper: https://arxiv.org/pdf/2610.14224. License: Apache 2.0.
- "A **harness** is the system around a model that enables it to act as an agent: prompts, tools, memory, skills, orchestration, and more. **Harnessing** is the process of optimizing that system."
- Two levels of recursion, model weights fixed: task-level recursion refines the execution harness for the current task through a contrastive "Propose–Probe–Compose" step "without ground-truth feedback"; harnessing-level recursion "updates a persistent *improvement harness* with adopted harnesses and evidence-supported lessons from each task".
- "The release supports **parallel and sequential recursion**, **OpenCode and Codex executors**, and **JobBench, LAB, and WorkBuddy-Bench**."
- "Harness² exposes eight editable components around the model: **system prompt, guardrails, memory, tool guidance, subagents, skills, scripts, and plugins**."

## Code layout (line counts from `wc -l` on the checkout)

- `harness2/core/`: 5688 lines; `harness2/substrate/`: 992; `harness2/cli/`: 1051; `harness2/benchmarks/`: 4180; top-level modules: 858.
- Largest core modules: `prompts.py` 1163, `schedule.py` 850, `recursion.py` 578, `context.py` 546, `proposer.py` 534, `selection.py` 505, `tree.py` 427, `spec.py` 277, `library.py` 222, `report.py` 165, `judge.py` 155, `ledger.py` 132, `runmark.py` 115. Substrates: `opencode.py` 395, `codex.py` 480.
- Imports are the Python standard library only (json, pathlib, dataclasses, shutil, subprocess, re, tempfile, threading, hashlib, concurrent.futures, tomllib, ...); no third-party package in core or substrate.

## How it runs

- `core/recursion.py`: "Parallel and sequential task-level recursion. Each mode schedules 4k rollouts and 3k improvement stages, including shared base executions. Invalid proposals receive one retry before inheriting the current harness."
- `core/proposer.py`: "Improver sessions with file access in an isolated context workspace. OpenCode reads output/answer.md or the final message; the Claude CLI reads the final message. Prompts use stdin, and empty replies raise an error." The model work of proposing, composing and judging is done by agent sessions, not direct model API calls.
- `substrate/base.py`: a substrate supplies `surface()` (the editable c1..c8 tree schema), `materialise()` (stage the tree as framework-native files), `execute()` (run rollouts through a benchmark-supplied launcher), `read_trajectory()` (render the framework's event stream) and `preflight()`.
- `substrate/opencode.py`: the OpenCode surface has always-on files `systemprompt.md`, `guardrails.md`, `LongTermMEMORY.md`, `tool_descriptions/tool_guidance.md` with `always_on_max=24_000` ("every token here competes with the agent's own output budget"); skills in `skills/<name>/SKILL.md` (frontmatter `name:` must match), sub-agents in `sub_agents/<name>/AGENT.md` (`mode: subagent`), scripts `scripts/<name>.py`, plugins `plugin/<name>.ts`. Three install modes: `workspace_agents_md` (JB: "AGENTS.md append + .opencode/{skills,agent} + scripts"), `home_dir_jinja` (WB), `workspace_config` (LAB). It runs OpenCode through its bun CLI with `--model`.
- `core/tree.py`: "The c1..c8 component tree: read, validate, write, diff — parametrised by SurfaceSpec." "The edit contract is omitted-is-inherited: a proposal emits only what it changes."
- The benchmarks run their tasks in containers (Harbor/Docker); 7 places in core and substrate use `subprocess`, `Popen`, `docker` or `harbor`.
