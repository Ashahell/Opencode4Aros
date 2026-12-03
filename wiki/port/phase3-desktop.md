# Phase 3 Desktop

> Sources: project work log, 2026-12-03
> Raw: [Phase 3 log](../../raw/port/2026-12-03-phase3-log.md)
> Updated: 2026-12-03

## Summary

The Zune desktop is split in two. A portable layer (`app/oc_view.c`, `app/oc_app.c`) turns the store into what the window shows and user actions into requests; it has host tests, including one against a real `opencode serve`. A thin Zune layer (`app/aros/`) draws it. The first slice connects, lists sessions, shows a transcript with tool cards, sends prompts, interrupts, and answers permissions. It passes on QEMU and on the real Dell.

## Parts

| Part | Job |
|---|---|
| `oc_view` | Session rows (top level, newest first, running flag, child count); transcript as the Markdown subset the transcript class draws; tool card = status + summary + first 8 output lines; status line (tokens, cost, running); permission line |
| `oc_app` | Owns the `oc_core`; selected session; new session, prompt (makes a session first when none is selected), interrupt, permission reply, all through `oc_send` so the UI never blocks; pump returns what to redraw |
| `transcript.c` | The S0.7 class, now converting text once per update, with a scrollbar, mouse wheel and follow-the-tail |
| `opencode.c` | Connect window (server, password, remember), main window (list, transcript, permission bar, composer, status), `ReadArgs` for unattended runs |

## Message shapes used

`Session.Message.Info` is a union tagged by `type`. Assistant `content` holds `text`, `reasoning` and `tool` items; a tool's `state.status` is `streaming`, `running`, `completed` or `error`. An `idle` message with outcome `failed` or `interrupted` is shown; `succeeded` is not. A prompt request returns once the message is queued, not when the agent finishes.

## Results

| Lane | Result |
|---|---|
| Host | `PASS view: 31 checks`; `PASS app: 26 checks` against a throwaway server |
| QEMU | `PASS desktop: connected, 1 sessions, prompt shown, transcript 50 bytes 91 px 14 draws, 0 notices` (started with `Run`) |
| Dell | `PASS desktop: connected, 1 sessions, prompt shown, transcript 252 bytes 153 px 12 draws, 0 notices` (started directly) |

The binary is 10335152 bytes (text 5569748), most of it curl, OpenSSL and the generated API.

## Zune notes

- The SDK has no `CheckMark()` macro; build one from `ImageObject` with `MUII_CheckMark`.
- Convert codesets results into malloc'd copies at once, so nothing is freed by the wrong allocator (the S0.7 crash).
- On the Dell, start the program directly: `Run` gives it no CLI (see [Phase 1 Foundations](phase1-foundations.md)).

## Still to do in Phase 3

Projects and locations, model and agent picker, slash commands, @file completion, prompt history, forms, pairing code and QR, a saved-server list, per-part collapsing, and a full coding session against a host with a model.

## See Also

- [Phase 2 Core](phase2-core.md)
- [Gate G2 Report](gate-g2-report.md)
- [All-C Client Design](c-client-design.md)
