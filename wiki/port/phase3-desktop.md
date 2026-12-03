# Phase 3 Desktop

> Sources: project work log, 2026-12-03
> Raw: [Phase 3 log](../../raw/port/2026-12-03-phase3-log.md)
> Updated: 2026-12-03

## Summary

The Zune desktop is split in two. A portable layer (`app/oc_view.c`, `app/oc_app.c`) turns the store into what the window shows and user actions into requests; it has host tests, including one against a real `opencode serve`. A thin Zune layer (`app/aros/`) draws it. The first slice connects, lists sessions, shows a transcript with tool cards, sends prompts, interrupts, and answers permissions. The second adds the server's session list, a project filter, agent and model pickers, slash commands, prompt history and saved servers. Both pass on QEMU and on the real Dell, where a free model answered a prompt and ran tools (`glob`, `read`) for a session driven from AROS.

## Parts

| Part | Job |
|---|---|
| `oc_view` | Session rows (top level, newest first, running flag, child count); transcript as the Markdown subset the transcript class draws; tool card = status + summary + first 8 output lines; status line (tokens, cost, running); permission line |
| `oc_app` | Owns the `oc_core`; selected session; new session, prompt (makes a session first when none is selected), interrupt, permission reply, agent and model switch, commands, all through `oc_send` so the UI never blocks; reads the server's session list on connect, reconnect and project change; pump returns what to redraw |
| `transcript.c` | The S0.7 class, now converting text once per update, with a scrollbar, mouse wheel and follow-the-tail |
| `opencode.c` | Connect window (server, password, remember), main window (list, transcript, permission bar, composer, status), `ReadArgs` for unattended runs |

## Session list and pickers

The store only holds sessions it has read or heard about, so the desktop also reads `GET /api/session` (top level, not archived, newest first, up to 200, optionally one project). Rows merge that list with the store; the store's copy wins.

Pickers show primary and `all` agents (not subagents or hidden ones), chat models as `providerID/modelID`, commands, and projects. Switching posts to `/api/session/{id}/agent` or `/model`; with no session selected, the choice goes into the next new session. A line starting with a known `/command` goes to `/api/session/{id}/command`; anything else is a prompt. History (at most 50) and saved servers live in the local settings document. Pop-up lists are `PopobjectObject` with a `Listview`, wired by notifications only (no hooks).

The default provider is `opencode` with free models (first `big-pickle`), so a fresh server can answer without any key.

## Message shapes used

`Session.Message.Info` is a union tagged by `type`. Assistant `content` holds `text`, `reasoning` and `tool` items; a tool's `state.status` is `streaming`, `running`, `completed` or `error`. An `idle` message with outcome `failed` or `interrupted` is shown; `succeeded` is not. A prompt request returns once the message is queued, not when the agent finishes.

## Results

| Lane | Result |
|---|---|
| Host | `PASS view: 31 checks`; `PASS app: 26 checks` against a throwaway server |
| QEMU | `PASS desktop: connected, 1 sessions, prompt shown, transcript 50 bytes 91 px 14 draws, 0 notices` (started with `Run`) |
| Dell | `PASS desktop: connected, 1 sessions, prompt shown, transcript 252 bytes 153 px 12 draws, 0 notices` (started directly) |
| Host, slice 2 | `PASS view: 46 checks`; `PASS app: 40 checks` |
| QEMU, slice 2 | `PASS desktop: connected, 8 sessions, 3 projects, 2 agents, 11 models, 4 commands, prompt shown, ...`; no model reply, as the lane's server has no internet |
| Dell, slice 2 | `PASS desktop: connected, 6 sessions, 3 projects, 2 agents, 10 models, 4 commands, prompt shown, reply shown, transcript 1208 bytes 881 px 29 draws, 0 notices`; the agent ran `glob` and `read` |

The binary is 10335152 bytes (text 5569748), most of it curl, OpenSSL and the generated API.

## Zune notes

- The SDK has no `CheckMark()` macro; build one from `ImageObject` with `MUII_CheckMark`.
- Convert codesets results into malloc'd copies at once, so nothing is freed by the wrong allocator (the S0.7 crash).
- On the Dell, start the program directly: `Run` gives it no CLI (see [Phase 1 Foundations](phase1-foundations.md)).

## Still to do in Phase 3

@file completion, forms, pairing code and QR, locations (sub-directories), per-part collapsing, streaming without redrawing the whole transcript, and the exit run: a full coding session. The LAN server's working directory is this repository, so that run needs a scratch project on the server side.

## See Also

- [Phase 2 Core](phase2-core.md)
- [Gate G2 Report](gate-g2-report.md)
- [All-C Client Design](c-client-design.md)
