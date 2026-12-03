# Phase 4 Desktop Parity

> Sources: project work log, 2026-12-03
> Raw: [Phase 4 log](../../raw/port/2026-12-03-phase4-log.md)
> Updated: 2026-12-03

## Summary

Phase 4 brings the AROS desktop closer to the upstream desktop app. The first slice adds a changes (diff) viewer with revert, a file browser and session search. The second adds a status window: MCP servers (connect and disconnect), providers, plugins, usage limits and git state. The third adds an ARexx port, menus with Amiga-key shortcuts and clipboard copy. All pass on QEMU and the Dell; on the Dell a model's edit was shown as a diff and reverted on disk from the AROS desktop.

## Changes and revert

The server gives per-file unified patches (`FileDiff.Info`: file, patch, additions, deletions, status) for a session's last turn (`/api/session/{id}/diff`) or for the git working copy (`/api/vcs/diff?mode=working`). `app/oc_diff.c` turns a patch into rows with old and new line numbers, and pairs deletions with additions for side by side. The Zune class OCDiffView draws them with tinted rows.

Revert is three calls: stage (back to before a user message, files included), clear (undo) and commit (keep). A staged revert shows in the session's `revert.messageID`.

On deep screens the tints are drawn as RGB (`RPTAG_PenMode` off, `RPTAG_FgColor`); on the QEMU screen ObtainBestPen gave grey for every tint.

## Files and search

The Files window lists the work directory (`/api/fs/list`, folders first), opens folders, and shows a file (`/api/fs/read/<path>`) as numbered lines; binary files show a note. Its Find field uses the file-name search. The Search field over the session list filters titles (`search` on `/api/session`). The protocol has a text-match type but no route for it, so there is no search inside files yet.

## Status window

`oc_app_info_refresh()` asks seven routes for the work directory: `/api/mcp`, `/api/provider`, `/api/plugin`, `/api/experimental/usage/limits`, `/api/vcs`, `/api/vcs/status` and `/api/vcs/branch`. Each part arrives on its own; a route that fails shows its error in place. Connect and Disconnect call `/api/experimental/mcp/{name}/connect|disconnect`; a disconnected server shows as `disabled`.

Provider answers carry settings such as an `apiKey`; the panel shows only name, id and activation. A fresh server listed 103 built-in plugins, so built-ins are one summary row unless one failed. Right after a server starts, `/api/vcs` and `/api/mcp` can be empty until the location has loaded; Refresh fetches again.

## ARexx, menus and clipboard

The ARexx port (`OPENCODE.1` on QEMU and the Dell) takes PROMPT, NEWSESSION, ABORT, OPEN, GETSTATUS, LASTREPLY, COPY [REPLY] and QUIT. The commands live in `app/oc_rexx.c`; the Zune hooks only convert the codeset and pass RESULT back. Zune matches a command by the length of the first word and replies to a word it does not know without an error, so the app checks the whole word itself; an unknown word still returns 0. The QEMU image has no Rexx interpreter (`rx` cannot start RexxMast), so tests use `tests/aros/ocrexx.c`, which sends one RexxMsg.

Copy writes FTXT to clipboard unit 0 through iffparse and reads it back. Menus cover the main actions; Amiga-C/V/X stay with the string gadgets.

## Model shown and prompt box

A model or agent pick stays until the next pick: it goes to the open session and to every new session, and it is saved per server in the client settings, so it also holds after a restart. The model picker shows what a session really ran with: the session's own choice, else the model on its newest reply, else the pick, else "default: <name>" from `/api/model/default` (asked again every 3 s while a fresh server has none). The main window opens filling the screen. Below the prompt, each drop-down is sized to its values: Agent narrow, Model widest, and "/", "@" and History wide enough for their lists (a pop-up list is only as wide as its button). A drop-down closes when the focus moves elsewhere (Zune closes a pop-up only on a choice, its button or its close request). The prompt field sits in a frame titled "Ask OpenCode" with a bold "Prompt" label and has keyboard focus when the window opens.

## Results

| Lane | Result |
|---|---|
| Host | `PASS diff: 24 checks`; `PASS view: 127 checks`; `PASS app: 95 checks` |
| QEMU | working-copy diff of this repository: `changes 10 files 284 rows, file 4069 bytes 132 lines, folder 10 entries, search 6 listed 6 titled` |
| QEMU, status | `status 7 parts mcp 2 providers 1 plugins 1 files 2`; `mcp echo: connected -> disabled`, then `disabled -> connected` |
| Dell, status | `status 7 parts ...`, `mcp echo: connected -> disabled` |
| QEMU, ARexx | PROMPT then LASTREPLY `PONG`; COPY `161 bytes, read back 161`; `P` -> 20, unknown session -> 10; QUIT ended the app |
| Dell, ARexx | LASTREPLY `PONG`; COPY `161 bytes, read back 161`; `P` -> 20; QUIT ended the app |
| QEMU and Dell, 0.7.0 | the PONG session shows Agent Build and Model Big Pickle (opencode) |
| Dell | model edit in a scratch project, then `changes 1 files 4 rows, revert staged`; the file was back to "hello world" on disk |

## Still to do in Phase 4

Worktrees, provider credentials, plugin updates; several windows or tabs, notifications, file drop; locale catalogs, keyboard shortcuts, theming; parity deviation notes.

## See Also

- [Phase 3 Desktop](phase3-desktop.md)
- [C Client Design](c-client-design.md)
- [Harness² on AROS](harness2-aros.md)
