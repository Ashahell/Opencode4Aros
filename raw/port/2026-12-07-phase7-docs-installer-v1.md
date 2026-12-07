# Phase 7 slice 7: docs, installer, screenshots, 1.0.0

> Source: project work log (this session)
> Collected: 2026-12-07
> Published: 2026-12-07

## Docs

- One source, `docs/OpenCode.md` (ASCII), becomes `OpenCode.guide` (AmigaGuide) and `OpenCode.html` through `tools/docgen.py`; `make docs` runs it, `make test` checks it, `make aros` puts both in the app drawer. docgen fails on non-ASCII text, links to missing nodes and guide lines wider than 76 columns; tables too wide for 76 columns become one wrapped entry per row.
- The guide has 15 nodes. `@wordwrap` is not used: it would join code and table lines, so the text is wrapped at 76 columns by docgen.
- On the QEMU lane, `SYS:Utilities/MultiView SYS:Utilities/OpenCode/OpenCode.guide` shows the main node with its Contents links.

## Icons

- `tools/mkicons.py` draws 46x46 PNG icons (normal and selected image) with Pillow and joins them with the SDK's `ilbmtoicon` and `dist/aros/icons/NAME.info.src`: OpenCode, OCUpdate, OpenCode.guide (default tool MultiView), Install-OpenCode (default tool C:IconX), ocworker-autostart (C:IconX) and the drawer.
- The drawer icon ships as `Icons/drawer.info` inside the archive, because the updater refuses archive paths outside the `OpenCode/` root.

## Installer

- The lane's AROS Installer is V43.3. It skips `askdir` and copies nothing. The current AROS tree has V44.10 (`workbench/utilities/Installer`); a cross-built V44.10 runs on the lane.
- Both read tooltypes from Installer's own icon (`sm_ArgList[0]`), not from the project icon. So `Install-OpenCode` is an IconX script (IconX makes the project's drawer the current folder) that runs `SYS:Utilities/Installer SCRIPT=OpenCode.install APPNAME=OpenCode MINUSER=AVERAGE DEFUSER=AVERAGE LOGFILE=T:OpenCode-install.log`.
- V44.10 findings: `select` counts from 1; `exists` gives 1 for a file and 2 for a drawer; `askbool` shows "Yes" selected but returns 0; `run` needs full paths ("C:Copy"), else "Couldn't load binary"; `copyfiles` asks "already exists. Replace it?" unless `( delopts "askuser" )` is given (copyfiles.c handles a local `delopts askuser` by clearing COPY_ASKUSER); `@installer-version` is (44<<16)+10.
- `OpenCode.install` aborts when `@installer-version` is below 2883584 (44<<16) with a note to copy the drawer by hand. On the lane, V43.3 shows "This Installer is too old for OpenCode (version 44 or newer is needed)."
- With V44.10, launched through WBRun on Install-OpenCode: welcome, logging, pretend, askdir (`SYS:Utilities`), copy, done. `SYS:Utilities/OpenCode` then holds OpenCode 10700232 bytes, OCUpdate 10176048, ocworker 10216872, OpenCode.guide 13369, OpenCode.html 15288, cacert.pem, the icons and both catalogs, and `SYS:Utilities/OpenCode.info` is made.
- No autostart question (askbool is wrong); the guide explains `ocworker-autostart`, which now takes `PROG=` for another drawer.
- The installed OpenCode starts from `SYS:Utilities/OpenCode`: the connect window without a saved server, and with a server URL the main window ("connected").

## Lane notes

- The lane has no lha and no tar; C:Unpack reads only AROS .pkg. The drawer was uploaded file by file.
- Mouse clicks through the QEMU tablet or the agent do not reach windows; keys through the QEMU monitor `sendkey` do (Tab between buttons, ret presses). Radio buttons are not in the tab chain. Keys go to the active window only: a window opened by `Run` from the agent's shell is not activated while an older requester is open, and then cannot be driven.
- `Break <n> ALL` closes Installer V43.3 but not V44.10's window.
- Screenshots from the lane can show the agent's log window; doc screenshots are cropped to the program's window.

## 1.0.0

- `OC_APP_VERSION` 1.0.0, `OC_APP_DATE` 07.12.2026; contrib recipe `OPENCODE_VERSION := 1.0.0`; notes in `dist/notes/1.0.0.md`.
- `make test`: rc 0. `make aros`: `PASS gates: 30 file(s), r12=0, libpthread absent`.
- `ci/release.sh 1.0.0` (dev, not published): `OpenCode-1.0.0-aros-x86_64.lha: 17 file(s), 8421983 bytes`; `OpenCode-1.0.0-aros-x86_64-dell.lha: 17 file(s), 8422504 bytes`; both feeds PASS.
- Vulkan4Aros `aros_arch_gate.py` on OpenCode, OCUpdate and ocworker of both builds: `RESULT: PASS`.
- Not done: the Dell could not be driven (its agent predates the bounded exec lane, proto>=2), so the installer was not run there.
