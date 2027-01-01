# Phase 4 Desktop Parity

> Sources: project work log, 2026-12-03; project work log, 2026-12-04; project work log, 2027-01-01
> Raw: [Phase 4 log](../../raw/port/2026-12-03-phase4-log.md); [Phase 4 finish log](../../raw/port/2026-12-04-phase4-finish-log.md); [Phase 4 findings](../../raw/port/2026-12-04-phase4-findings.md); [Catalog names german/dutch, and request bodies wiped in oc_net](../../raw/port/2026-12-08-catalog-names-and-request-wipe.md); [The LASTREPLY limit](../../raw/port/2026-12-31-lastreply-limit.md); [LASTREPLY on the Dell and from real ARexx scripts](../../raw/port/2026-12-31-lastreply-dell-and-arexx.md); [The notification server holds the app's folder](../../raw/port/2027-01-01-stuck-folder-notification-server.md)
> Updated: 2027-01-01

## Summary

Phase 4 brings the AROS desktop closer to the upstream desktop app. The first slice adds a changes (diff) viewer with revert, a file browser and session search. The second adds a status window: MCP servers (connect and disconnect), providers, plugins, usage limits and git state. The third adds an ARexx port, menus with Amiga-key shortcuts and clipboard copy. The last slice adds keys, plugin updates, worktrees, session tabs, notifications, file drop, locale catalogs and Zune theming, and the deviation notes; Phase 4 is complete. All pass on QEMU and the Dell; on the Dell a model's edit was shown as a diff and reverted on disk from the AROS desktop.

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

The ARexx port (`OPENCODE.1` on QEMU and the Dell) takes PROMPT, NEWSESSION, ABORT, OPEN, GETSTATUS, LASTREPLY, COPY [REPLY] and QUIT. The commands live in `app/oc_rexx.c`; the Zune hooks only convert the codeset and pass RESULT back. Zune matches a command by the length of the first word and replies to a word it does not know without an error, so the app checks the whole word itself; an unknown word still returns 0. Neither the QEMU image nor the Dell has a Rexx interpreter (`rx` cannot start RexxMast), so tests use `tests/aros/ocrexx.c`, which sends one RexxMsg. On 2026-12-31 Regina 3.5, built from AROS contrib with our SDKs (`build/regina`, git-ignored), ran real scripts through `rx` in QEMU and on the Dell, the guide's `ask.rexx` among them. Put `regina.library` in a `Libs` folder beside RexxMast: AROS finds it there and no assign changes.

LASTREPLY returns the whole reply. It used to cut at the first 4 KB: on 2026-12-30 a reply full of umlauts arrived as 3796 bytes, with no sign the rest was missing. Fixed 2026-12-31: the result fills a growable buffer, and the limit of one ARexx string (65535 bytes, `CreateArgstring`'s length is a UWORD) is applied once, on the converted text; a longer reply fails with 10 and an empty result instead of being cut, and COPY REPLY copies the whole reply whatever its length.

Copy writes FTXT to clipboard unit 0 through iffparse and reads it back. Menus cover the main actions; Amiga-C/V/X stay with the string gadgets.

## Model shown and prompt box

A model or agent pick stays until the next pick: it goes to the open session and to every new session, and it is saved per server in the client settings, so it also holds after a restart. The model picker shows what a session really ran with: the session's own choice, else the model on its newest reply, else the pick, else "default: <name>" from `/api/model/default` (asked again every 3 s while a fresh server has none). The main window opens filling the screen. Below the prompt, each drop-down is sized to its values: Agent narrow, Model widest, and "/", "@" and History wide enough for their lists (a pop-up list is only as wide as its button). A drop-down closes when the focus moves elsewhere (Zune closes a pop-up only on a choice, its button or its close request). The prompt field sits in a frame titled "Ask OpenCode" with a bold "Prompt" label and has keyboard focus when the window opens.

## Keys, plugins and worktrees

The status window became a register with four pages: Overview, Providers, Plugins and Worktrees, and its panel now has 9 parts (integration and worktree added). Providers lists integrations from `GET /api/integration`; Set key... stores a key with `POST /api/integration/{id}/connect/key`, Remove key uses `DELETE /api/credential/{id}`. Keys show by label only: `GET /api/credential` returns key values, so the app never calls it. Plugins checks with `POST /api/plugin/check` and updates the selected ones. Worktrees lists, creates and removes them per project; for a folder whose project is not known yet it asks `GET /api/location` first.

## Tabs, notifications and file drop

Open sessions get a tab row (at most 8; past 8 the oldest unselected tab closes), with Next tab ".", Previous tab "," and Close tab "W" in the menu; tabs are saved per server. Alerts (a run finished, a permission or question waits) go to `application.library` pop-ups where the library exists (the Dell) and to the notice line elsewhere (QEMU); a double-click on a pop-up opens that session. The window is an AppWindow: a dropped file is attached and "@name " added to the prompt, and the prompt carries it as a data: URL (4 MB at most).

**The app's folder can stay "in use" after it ends.** The first pop-up makes AROS start `SYS:System/Notifications`, and that server takes over the app's current folder and keeps running. The folder can be deleted once the server stops or the machine restarts. Shown in QEMU with the C app and the Blood build alike; not when the server was already running. This is AROS's start of the server (no `NP_CurrentDir`, still so in upstream `89c69bf03c`, 2027-01-01), not our code, and the app needs no change.

## Catalogs and theming

All window strings (128) come from `OpenCode.cd` through `locale.library`; Dutch and German catalogs ship, built by `tools/catcomp.py`, which `make test` also uses to check each translation. Since 2026-12-08 the sources are `german.ct` and `dutch.ct` (language lines still `deutsch` and `nederlands`, as in AROS's own catalogs) and the drawers `Catalogs/german` and `Catalogs/dutch`; locale.library finds a catalog under either the native or the on-disk name from Locale prefs, but `LANG` must name the drawer. Notices from the shared C core stay English. The transcript and changes viewer backgrounds follow Zune prefs.

## Deviation notes

`parity/deviations/AR01`..`AR07` record where the AROS app differs from the TypeScript app, in the upstream cli-rs format: tabs capped, dropped files inline, notifications, catalogs, keys by label, Zune theme, worktree project lookup.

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
| Host, finish | `PASS view: 135 checks`; live `PASS core: 9 checks`, `PASS app: 130 checks` |
| Host, LASTREPLY limit | `PASS app: 147 checks, 0 failure(s)`, `PASS view: 135 checks, 0 failure(s)`; with the old 4096-byte cut put back, the three length checks fail (`got 4095`) |
| QEMU, LASTREPLY limit | both targets: replies of 4097 and 65535 bytes arrive whole, 65536 gives 10 and an empty result, COPY REPLY takes 65536 |
| Dell, LASTREPLY limit | the same results as QEMU, every byte compared |
| Real ARexx scripts (Regina), LASTREPLY | both targets in QEMU and the Dell: 100, 4097 and 65535 bytes whole, 65536 gives RC 10 and no RESULT; published 1.0.2 returns 3465 bytes with RC 0 for the three long ones |
| QEMU, finish | drop `note.txt 15 bytes, sent inline`; alerts through the notice line; TABS stage 6, previous-tab ok; KEYTEST=deepseek `stored -> removed`; worktree made, listed, removed; plugins checked |
| Dell, finish | `tabs stage 6, previous-tab ok`, `alerts 1 shown 1 (application.library, finished pop-up)`, `lang nederlands: _Nieuwe sessie`, `drop note.txt 15 bytes, sent inline`; `status 9 parts`, `key deepseek: stored -> removed (200 providers)`, `plugins checked` |
| Dell | model edit in a scratch project, then `changes 1 files 4 rows, revert staged`; the file was back to "hello world" on disk |

## Fixes from the Dell

On the Dell the first tab run failed: a refresh of the session list sends the list's select notification with no row active, and the app deselected the session. The list's select now acts only on a real row that differs from the selection.

## See Also

- [Phase 3 Desktop](phase3-desktop.md)
- [C Client Design](c-client-design.md)
- [Harness² on AROS](harness2-aros.md)
