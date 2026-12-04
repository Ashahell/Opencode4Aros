# AROS Core: Zune Classes and System Libraries

> Sources: aros-development-team/AROS GitHub tree listing, 2026-12-02; project work log, 2026-12-04
> Raw: [AROS core listing](../../raw/aros/aros-core-tree-listing.md); [Phase 4 findings](../../raw/port/2026-12-04-phase4-findings.md)
> Updated: 2026-12-04

## Overview

The AROS core tree (not contrib) provides the native desktop toolkit: Zune (MUI-compatible) with `texteditor`, `nlist`, `listtree`, `betterstring`, `busy`, `calltips`, `flexgroup`, `qrcode`, `aboutwindow`, `prefswindow`. System libraries include `mbedtls`, `codesets`, `utf8proc`, `expat`, `freetype2`, `z`, `zstd`, `libssh`, `application`, `popupmenu`, `asyncio`, `uuid`, `vulkan`, `mesa`, `llvm`. Crosstools: `gnu`, `llvm`, `rust`.

## Desktop widget mapping

| OpenCode desktop element | Zune class |
|---|---|
| Session sidebar / projects tree | `listtree` / `nlist` |
| Message transcript | custom `Area` subclass (rich text) or `texteditor` read-only |
| Prompt composer | `texteditor` + `calltips` (slash commands, @files) |
| Model / agent pickers | `popupmenu`, Cycle, `betterstring` |
| Permission / form dialogs | Zune `Window` + Group |
| Busy / streaming indicator | `busy` |
| Pairing QR (phone client) | `qrcode` (not used: the port has no phone pairing) |
| Settings | `prefswindow` |
| Diff view | custom class (two `nlist` columns) |
| Terminal (pty endpoints) | none — needs a VT class (gap) |

## Text and encoding

- `codesets` + `utf8proc` convert server UTF-8 to the screen charset; Zune text classes are not UTF-8 native, so rich transcript rendering should draw via `freetype2`/`ttengine`-style custom class.
- `application.library` gives single-instance + Docky/notification hooks.

## Lessons from the port (Phase 4)

- `application.library` is optional: the QEMU image lacks it, the Dell has it. Notifications use `RegisterApplicationA` and `NotifyA` (title max 64 chars, text max 160, `APPNOTIFY_BackMsg`); a double-click on the pop-up comes back on `APPATTR_Port` as `APPLIBMT_CustomMsg`.
- `MUIM_List_Clear` fires a `MUIA_List_Active` notification with no row active; a list refresh must not be read as a user choice.
- Group InitChange/ExitChange relayouts can undo a `ChangeWindowBox`; open a window full size through Zune instead.
- `MUIM_DrawBackground` with `MUII_ReadListBack` lets a custom class follow Zune prefs.
- An AppWindow delivers drops to `MUIA_AppMessage` notifications on the object under the pointer.
- `locale.library` catalogs are IFF `FORM CTLG` (`FVER`, `LANG`, `STRS`), ISO-8859-1, found in `PROGDIR:Catalogs/<language>/`.

## See Also

- [AROS-contrib components](aros-contrib-components.md)
- [Porting strategy](../port/porting-strategy.md)
