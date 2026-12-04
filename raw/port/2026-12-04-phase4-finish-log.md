# Phase 4 finish log (worktrees, credentials, plugins, tabs, notifications, drop, catalogs, theming, deviations)

> Source: project work log (this repository)
> Collected: 2026-12-04
> Published: 2026-12-04

## Server routes used

- `GET /api/integration?location[directory]` gives `{id, name, methods, connections}` per integration; the list fills asynchronously on a fresh server.
- `POST /api/integration/{id}/connect/key {key, label}` stores a key; `DELETE /api/credential/{id}` removes one. `GET /api/credential` returns key values, so the app never calls it.
- `GET /api/worktree?projectID=` returns a bare array of `{directory, strategy}`; `POST /api/worktree {projectID, name?, branch?}` returns `{directory}`; `DELETE /api/worktree {projectID, directory, force}`.
- `GET /api/location?location[directory]=X` returns `{directory, project:{id,...}}`; used when a new folder's project is not known yet.
- `POST /api/plugin/check {}` returns `{data:[Plugin.Info]}`; `POST /api/plugin/update {targets:[...]}`.
- Prompt `files` accept `{uri:"data:mime;base64,...", name}`; the server stores them inline (`"source":{"type":"inline"}` with data, mime and name).

## What was built (version 0.8.0)

- Status window is a RegisterGroup: Overview, Providers (keys list, Set key..., Remove key), Plugins (Check for updates, Update selected), Worktrees (name, Create, Open as folder, Remove). The status panel has 9 parts (the old 7 plus integration and worktree).
- Key window: secret field and a label; the key is wiped after saving. Keys show by label only.
- Tabs: a tab row above the transcript, `OC_APP_TABS_MAX` 8; past 8 the oldest tab that is not selected closes. Menu: Next tab ".", Previous tab ",", Close tab "W". Open tabs are saved per server and restored at start. A tab label is marked "* " while running and "! " while waiting.
- Notifications: alerts (finished, permission, question) through `application.library` NotifyA (title max 64 chars, text max 160); a double-click on the pop-up selects the session and brings the window to front. Without the library the alert goes to the notice line. Alerts are quiet until 5 s after the first connect.
- File drop: the window is an AppWindow; a file dropped on the prompt, transcript or session list is read, attached (`OC_APP_ATTACH_MAX` 4 MB) and "@name " is appended to the prompt. The next prompt that names it carries the file as a data: URL.
- Locale catalogs: `app/aros/catalogs/OpenCode.cd` (128 strings), `nederlands.ct`, `deutsch.ct`; `tools/catcomp.py` (header, catalog, check) writes `app/aros/strings.h` and IFF CTLG catalogs into `Catalogs/<language>/OpenCode.catalog`. `make test` checks each .ct.
- Theming: transcript and changes viewer backgrounds use MUIM_DrawBackground with MUII_ReadListBack, so they follow Zune prefs.
- Window: opens full size through Zune (no MUIA_Window_ID); tab-row relayouts had raced with ChangeWindowBox and shrunk it.
- Deviation notes: `parity/deviations/AR01`..`AR07` in the upstream cli-rs format (TypeScript / AROS / Reason).

## Fixes found on the Dell

- First Dell run: `FAIL desktop: ... reply none ... tabs stage 2, previous-tab missing`. The server had answered PONG within a second; the tab test had opened a new session before the reply arrived.
- A list refresh clears the session list, which sends the select notification with no row active; the app then deselected the session. Fix: the list's select only acts on a real row that differs from the selected session.
- The tab test now waits for the reply and the dropped file before it starts.

## Results

- Host: `PASS view: 135 checks`; live `PASS core: 9 checks`, `PASS app: 130 checks`.
- `make aros`, `make aros-dell`: `PASS gates: 18 file(s), r12=0, libpthread absent`.
- QEMU: drop `note.txt 15 bytes, sent inline`; alerts 1 shown through the notice line (no application.library on QEMU); catalogs Dutch "_Nieuwe sessie", German "_Neue Sitzung"; TABS stage 6, previous-tab ok; KEYTEST=deepseek `stored -> removed`; WORKTREE made, listed, removed; PLUGINS checked.
- Dell: `PASS desktop: connected, 105 sessions, ... reply shown, ... drop note.txt 15 bytes, sent inline, tabs stage 6, previous-tab ok, 6 buttons after close (7 tabs before), now 6 tabs 6 buttons, alerts 1 shown 1 (application.library, finished pop-up), lang nederlands: _Nieuwe sessie`; then twice more with LANG=deutsch (`lang deutsch: _Neue Sitzung`), both PASS.
- Dell: `PASS desktop: ... status 9 parts mcp 2 providers 3 plugins 1 files 2 (git, on master, 1 branch; 2 changed files, +2 -0), key deepseek: stored -> removed (200 providers), plugins checked, 1 listed`.
- Model on the scratch server: `nvidia/minimaxai/minimax-m3.1-flash`.
