# Phase 3 Desktop

> Sources: project work log, 2026-12-03
> Raw: [Phase 3 log](../../raw/port/2026-12-03-phase3-log.md); [release 1.0.1 on the Dell](../../raw/port/2026-12-30-release-1.0.1-on-the-dell.md)
> Updated: 2026-12-30

## Summary

The Zune desktop is split in two. A portable layer (`app/oc_view.c`, `app/oc_app.c`) turns the store into what the window shows and user actions into requests; it has host tests, including one against a real `opencode serve`. A thin Zune layer (`app/aros/`) draws it. The first slice connects, lists sessions, shows a transcript with tool cards, sends prompts, interrupts, and answers permissions. The second adds the server's session list, a project filter, agent and model pickers, slash commands, prompt history and saved servers. The third adds forms, @file mentions, pairing codes and queued prompts. The fourth makes tool cards open and close with a click and lays out only the changed tail of the transcript. The fifth adds folders (locations) inside a project, which completes the Phase 3 feature list. All pass on QEMU and the real Dell. **The Phase 3 exit run passed on the Dell and on QEMU**: from the AROS desktop, a free model wrote, built, ran and committed a small C program in a scratch project. On QEMU the guest reached a scratch server on the host through a socket bridge into the lane's network namespace.

## Parts

| Part | Job |
|---|---|
| `oc_view` | Session rows (top level, newest first, running flag, child count); transcript as the Markdown subset the transcript class draws; tool card = status + summary + first 8 output lines; status line (tokens, cost, running); permission line |
| `oc_app` | Owns the `oc_core`; selected session; new session, prompt (makes a session first when none is selected), interrupt, permission reply, agent and model switch, commands, all through `oc_send` so the UI never blocks; reads the server's session list on connect, reconnect and project change; pump returns what to redraw |
| `transcript.c` | The S0.7 class, now converting text once per update, with a scrollbar, mouse wheel and follow-the-tail; keeps each line's position so an update lays out only from the first changed line, and reports the line under a click |
| `opencode.c` | Connect window (server, password, remember), main window (list, transcript, permission bar, composer, status), `ReadArgs` for unattended runs |

## Session list and pickers

The store only holds sessions it has read or heard about, so the desktop also reads `GET /api/session` (top level, not archived, newest first, up to 200, optionally one project). Rows merge that list with the store; the store's copy wins.

Pickers show primary and `all` agents (not subagents or hidden ones), chat models as `providerID/modelID`, commands, and projects. Switching posts to `/api/session/{id}/agent` or `/model`; with no session selected, the choice goes into the next new session. A line starting with a known `/command` goes to `/api/session/{id}/command`; anything else is a prompt. History (at most 50) and saved servers live in the local settings document. Pop-up lists are `PopobjectObject` with a `Listview`, wired by notifications only (no hooks).

The default provider is `opencode` with free models (first `big-pickle`), so a fresh server can answer without any key.

## Forms, files and queued prompts

`app/oc_form.c` holds the form rules: field types string, number, integer, boolean, multiselect and external; `hidden`; `when` conditions (eq/neq) against the current answer; checks for required, ranges, whole numbers, lengths, item counts and known options. Only shown fields are sent. The Zune form window has one row per field and hides rows as conditions change; Submit replies, Cancel or closing the window cancels.

An `@` pop-up searches `/api/fs/find` for the word after the last `@` and puts `@path` into the composer. A picked path still written in the prompt becomes a `file://` attachment; the server stores the file's content with the message.

A prompt sent while the session is busy waits in the session inbox; the transcript ends with a "Queued" block for those.

The connect window takes a pair code; `oc_pair()` turns it into a token that becomes the saved password.

Since 2026-12-30 (commit 3ad8b7a, after release 1.0.1) the connect window says why a connection failed. `oc_connect_why()` tells a bad address, an unknown host, no server, a refused password, a server error, something that is not OpenCode and a missing TCP/IP stack apart; before, all of them said "Could not start the connection". The window is also wide enough for a whole address: on the Dell a doubled `http://` could not be seen. `tests/net/test_connect.c` covers each case. Raw: [release 1.0.1 on the Dell](../../raw/port/2026-12-30-release-1.0.1-on-the-dell.md)

## Folders and phone pairing

> **Status: Outdated (2026-12-03).** Phone pairing by QR code was removed the same day: the owner does not want OpenCode on a phone. The connect window's pair code stays. The paragraph about it is kept for the record.

A session runs in a directory (`location.directory`). The desktop offers a project's root, its sandboxes and every directory its sessions use, or takes a typed path below the root. New sessions are created there (`location` in POST `/api/session`) and the list shows only sessions in exactly that directory (`directory` on GET `/api/session`). Outside git a sub-directory can be a project of its own, so with a folder chosen the list is not also filtered by project.

"Pair phone" asks the server for a one-time code (POST `/api/pair`, valid 5 minutes) and shows `<server>/auth/connect/<code>` as a QR code drawn in exact black and white. `app/oc_qr.c` encodes byte mode at error correction M, versions 1-10; the host test reads every symbol back with `zbarimg`. On QEMU a screen capture of the window decoded to the link, and the code redeemed once (HTTP 200, then 401).

## Exit run

On 2026-12-03, on the Dell, against a server of ours in a scratch git project: one prompt asked for `hello.c`, a Makefile, a build, a run and a commit. The agent used `shell`, `read` and `write`, built and ran the program (`Hello from AROS`), and committed `0f75089 Add hello program and Makefile`. The desktop reported `reply shown, ... transcript 4834 bytes 2203 px 126 draws, 0 notices`.

On QEMU the lane's server has no internet, so a second server of ours ran on the host in another scratch project, and `socat` carried a unix socket into the lane's network namespace, where the guest reached it as `10.0.3.2:4097`; the lane script did not change. The agent used `shell` and `write`, `./hello` printed `Hello world`, and the commit was `a3d3bb6 Add hello world program and Makefile`. A first prompt that named AROS sent the model searching the host for AROS compilers until the window closed, so prompts for scratch runs should keep it to the project. The AROS shell rejected prompt lines with a `;` or of about 190 characters or more.

## Tool cards and layout

`oc_view_transcript_tools()` takes the ids of toggled tools (each shows the other way from the Full output switch) and returns the lines each card covers. A click in the transcript gives the source line; the card there flips. The transcript class keeps, per source line, its byte offset, top y and whether it is inside a code block; a new text lays out from the line with the first changed byte, and drawing starts at the first visible line. On the Dell, a 215-line transcript took 26 layouts that laid out 260 lines in all, and one toggle opened a `read` card from 738 to 15794 bytes.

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
| Host, slice 3 | `PASS view: 69 checks`; `PASS app: 57 checks` (forms answered and cancelled, @file attached) |
| QEMU, slice 3 | form answered from the widgets `{'n': 3, 'ok': True}`; @file prompt queued with README.md attached; `forms 1/1, files 1` |
| Dell, exit run | `PASS desktop: connected, 1 sessions, 1 projects, 2 agents, 10 models, 4 commands, prompt shown, reply shown, forms 0/0, files 0, transcript 4834 bytes 2203 px 126 draws, 0 notices` |
| Host, slice 4 | `PASS view: 80 checks`; `PASS app: 57 checks` |
| QEMU, exit run | `PASS desktop: connected, 3 sessions, 2 projects, 2 agents, 10 models, 4 commands, prompt shown, reply shown, forms 0/0, files 0, transcript 2960 bytes 1410 px 70 draws, 0 notices` |
| Dell, slice 4 | `... transcript 16495 bytes 3485 px 26 draws 215 lines, laid 260 in 26 layouts, toggles 1 (738 -> 15794 bytes), 0 notices` |
| Host, slice 5 | `PASS view: 99 checks`; `PASS qr: 42 checks`; `PASS app: 71 checks` |
| QEMU, slice 5 | `... folder 1 sessions, session there, pair shown v4, 0 notices`; QR read back from the screen and redeemed once |
| Dell, slice 5 | `... prompt shown, reply shown, ... folder 1 sessions, session there, pair shown v4, 0 notices` |
| Dell, slice 2 | `PASS desktop: connected, 6 sessions, 3 projects, 2 agents, 10 models, 4 commands, prompt shown, reply shown, transcript 1208 bytes 881 px 29 draws, 0 notices`; the agent ran `glob` and `read` |

The binary is 10335152 bytes (text 5569748), most of it curl, OpenSSL and the generated API.

## Zune notes

- Injected clicks and keys from the test agent did not reach the app's windows on QEMU; `--ui-close` did. Unattended runs use `AUTOFORM` (submit forms as the widgets hold them), `FIND=word` (pick the first match and send) and `TOGGLE` (flip the first finished tool card through the class's own layout), and `FOLDER=path` instead (`PAIR` existed while phone pairing did).
- The SDK has no `CheckMark()` macro; build one from `ImageObject` with `MUII_CheckMark`.
- Convert codesets results into malloc'd copies at once, so nothing is freed by the wrong allocator (the S0.7 crash).
- On the Dell, start the program directly: `Run` gives it no CLI (see [Phase 1 Foundations](phase1-foundations.md)).

## Still to do in Phase 3

Nothing from the feature list. Phase 4 starts with the diff viewer and file browser.

## See Also

- [Phase 2 Core](phase2-core.md)
- [Phase 4 Desktop Parity](phase4-parity.md)
- [Gate G2 Report](gate-g2-report.md)
- [All-C Client Design](c-client-design.md)
