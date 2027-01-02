# ocb as a Blood Reference

> Sources: [ocb README](https://github.com/DanielOu1208/ocb); [ocb docs/DETAILS.md](https://github.com/DanielOu1208/ocb/blob/main/docs/DETAILS.md)
> Raw: [ocb engine/ as a Blood reference](../../raw/port/2027-01-02-ocb-engine-reference.md); [Ideas borrowed from ocb](../../raw/port/2027-01-02-ocb-ideas-borrowed.md)
> Updated: 2027-01-02

DanielOu1208/ocb is OpenCode's terminal app and server
rewritten as one program in Blood (MIT, unofficial,
experimental): 401 files, Apple Silicon/macOS 15+ only,
pinned to Blood 0.0.25, single 9 MB binary, ~4.8 MB RAM
at rest against OpenCode's 449 MB.

It is a **reference, not a drop-in**: ocb embeds the
engine, providers, tools and MCP locally, while this
project keeps the engine on the host and AROS thin (Zune
client + `ocworker`). Its `--opencode` / `--server` mode
— screen only, the real server does the work — matches
this project's client-only model. ocb lacks Code Mode,
`serve`/`acp`, the desktop/web server, automations,
remote machines, most OAuth sign-ins and
Bedrock/Azure/Vertex.

## What to consult first

The `engine/` modules are pure Blood with `*_tests.blood`
twins. For remaining pure logic in the `blood` branch,
consult in this order: agent core (`core`, `core_turn`,
`core_compact`, `core_listen`, `core_api`, `core_parts`,
`core_form`, `core_settings`, `core_tools`, `core_events`,
`core_allow`); providers (`providers`, `catalogue`,
`model`, `credentials`, `logins`, `signin`, `idtoken`,
`partners`, `money`, `tokens`, `stats`); files and tools
(`files`, `shell`, `shell_line`, `tools`, `toolbox`,
`edit`, `patch`, `patching`, `revert`, `undo`,
`git_diffs`, `trees`, `worktrees`, `repositories`, `vcs`);
config and skills (`settings`, `instructions`, `skills`,
`plugins`, `plugin_script`, `plugin_talk`, `packages`,
`custom`, `rules`, `saved_rules`, `references`,
`own_commands`); sessions and store (`store`,
`store_lines`, `store_shown`, `sessions`, `session_api`,
`snapshots`, `logbook`, `titles`, `to_turns`, `reply`,
`talk`, `variants`, `goal`, `judging`, `attempts`, `blobs`,
`transfer`); search and web (`search`, `search_web`,
`web`, `html`, `curl`); jobs and agents (`jobs`, `agents`,
`agents_report`, `generate`, `index`, `project`).

Top-level modules (`chat`, `transcript`, `diffs`,
`markdown`, `fuzzy`, `words`, `lines`, `net`, `json`,
`theme*`, `keymap`, `commands`, `compose`, `prompt_view`,
`tabs`, `sidebar`, `rail`, `boxes`, `view`, `main`, `cli`,
`args`, `options`) are the terminal screen, not the
engine; `host/host.mjs` is the JavaScript plugin host.

## Caveats

Prompts, themes and behaviour come from OpenCode (also
MIT); any code taken from ocb needs attribution via its
`THIRD_PARTY_NOTICES.md`. The Blood 0.0.25 pin differs
from this project's blood-aros fork (0.0.30), so modules
may need re-checking before use. Its `bench/*.sh` harness
drives the built binary with fake providers/servers
(`bench/fake_*.py`), never real ones — worth copying for
our replay/fuzz tests.

## Borrowed, 2027-01-02

Checked each candidate against this tree first. Crash-safe
local persistence was already present (`oc_local_save`
writes `.new` then renames), so only the test idea was
taken: `tests/unit/test_local.c` proves a truncated
`client.json` with a stale `.new` loads fresh and a
later save survives a reload. Undo is server-owned
(stage + explicit commit), so ocb's local file guard
does not map. Prompt history (last 50, persisted) was
already present; `@`-lines/agents need server-side
prompt semantics and were not taken. No append-only
JSONL rewrite. See
`raw/port/2027-01-02-ocb-ideas-borrowed.md`.
