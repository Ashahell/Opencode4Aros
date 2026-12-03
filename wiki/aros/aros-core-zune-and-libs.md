# AROS Core: Zune Classes and System Libraries

> Sources: aros-development-team/AROS GitHub tree listing, 2026-12-02
> Raw: [AROS core listing](../../raw/aros/aros-core-tree-listing.md)
> Updated: 2026-12-03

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

## See Also

- [AROS-contrib components](aros-contrib-components.md)
- [Porting strategy](../port/porting-strategy.md)
