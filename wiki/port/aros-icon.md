# OpenCode AROS Workbench icon

> Sources: project work log, 2026-12-09
> Raw: [icon and category decision record](../../raw/port/2026-12-09-icon-and-category.md)
> Updated: 2026-12-09

## Overview

OpenCode for AROS ships a native 46x46 Workbench tool icon drawn programmatically with Pillow and
joined with the AROS SDK's `ilbmtoicon`. The icon depicts a terminal screen with code brackets
`</>`, a command prompt `>`, and a cursor — the project's visual identity on the AROS desktop.

## Icon design

| Element | Description | Color |
|---------|-------------|-------|
| Canvas | 46x46 RGBA, transparent background | — |
| Screen | Rounded rectangle (5,5)-(40,33) with drop shadow | INK (#181A21) |
| Border | Screen outline | OUTLINE (#5A5E68) |
| Code brackets | `</>` monogram, left side of screen | ACCENT (#40A0FF) |
| Prompt | `>` command prompt, right side of screen | PAPER (#ECECE4) |
| Cursor | Underscore below prompt | ACCENT (#40A0FF) |
| Stand | Base at bottom of icon | OUTLINE (#5A5E68) |

The selected (highlighted) image is the normal image dimmed to 0.7x brightness, matching AROS
Workbench icon convention.

## Build pipeline

`tools/make_opencode_icon.py` drives the build:

1. Draws the normal image (PNG) with Pillow
2. Draws the selected image (PNG) by dimming to 0.7x brightness
3. Calls `build/sdk/tools/ilbmtoicon` with the `.info.src` description, both PNGs, and output path

The `.info.src` source (`dist/aros/icons/OpenCode.info.src`) specifies:

```
TYPE = TOOL
STACK = 262144
```

## Output

- `dist/ports/network/opencode/icons/OpenCode.info` — built icon, verified as "Amiga Workbench tool
  icon" by `file`
- Previous `OpenCode.info` replaced with the new drawn icon

## Category decision (pending)

The port currently lives under `network/opencode` in the AROS Ports tree. `network/` is a weak fit
— network transport to `opencode serve` is a means, not OpenCode's purpose. OpenCode is a developer
tool (diff viewer, file browser, machine worker for building C projects, ARexx port, Zune coding
assistant). Available Ports categories: archive audio devel emulation filetool game graphics library
network office print scientific shell text video. `devel/opencode` is the best fit, pending the
unresolved contrib-vs-ports destination decision.

## See Also

- [Phase 7 Hardening](phase7-hardening.md) (slice 7: docs, installer, icons, v1.0)
- [Packaging a Program for AROS Ports](../aros/ports-packaging.md)
- [Packaging a Program for AROS Contrib](../aros/contrib-packaging.md)
