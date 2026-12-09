# OpenCode AROS Workbench icon and category decision

> Source: project work log and design decision, 2026-12-09
> Collected: 2026-12-09
> Published: Unknown

## OpenCode AROS Workbench icon

A 46x46 Workbench tool icon for OpenCode was drawn programmatically with Pillow and joined
with the AROS SDK's `ilbmtoicon` into `OpenCode.info`.

### Icon design (`tools/make_opencode_icon.py`)

- Canvas: 46x46 RGBA, transparent background
- Screen: rounded rectangle (5,5)-(40,33), INK fill (#181A21), OUTLINE border (#5A5E68)
- Code brackets `</>` in ACCENT blue (#40A0FF), left side of screen
- Command prompt `>` in PAPER white (#ECECE4), right side of screen
- Cursor underscore in ACCENT below the prompt
- Stand/base at bottom in OUTLINE color
- Selected image: normal image dimmed to 0.7x brightness

### Build

- Source: `dist/aros/icons/OpenCode.info.src` (TYPE = TOOL, STACK = 262144)
- Tool: `build/sdk/tools/ilbmtoicon` with normal and selected PNGs
- Output: `dist/ports/network/opencode/icons/OpenCode.info`
- Verified: `file` reports "Amiga Workbench tool icon"

### Palette

| Name | RGB | Usage |
|------|-----|-------|
| INK | 24,26,33 | Screen fill |
| PAPER | 236,236,228 | Prompt text, text |
| ACCENT | 64,160,255 | Code brackets, cursor |
| SHADOW | 0,0,0,90 | Drop shadow |
| OUTLINE | 90,94,104 | Border, stand |

## Category decision: networking vs. devel

OpenCode was previously categorized under `network/opencode` in the AROS Ports tree. After review,
`network/` is a weak fit — network transport to `opencode serve` is a means, not OpenCode's
purpose. OpenCode is fundamentally a developer tool: diff viewer, file browser, machine worker
for building and running C projects on AROS, ARexx port, Zune desktop coding assistant.

Available Ports top-level categories: archive audio devel emulation filetool game graphics
library network office print scientific shell text video. No `Development/` category exists in
the AROS workbench tree (workbench/ has: c classes devs expansion fonts fs hidds libs locale
network prefs printers rexxc s storage system tools utilities).

Options:
- `network/opencode` (current): weak fit; transport is not the product
- `devel/opencode`: best fit; developer tool
- `shell/opencode`: partial; ARexx port + machine worker but primarily a GUI app
- `utilities/opencode`: weak; too vague

Recommendation: `devel/opencode`, pending the unresolved contrib-vs-ports destination decision.

## Contrib vs. ports destination (unresolved)

- Contrib PR #97 closed; maintainer Kalamatee's review asked for sources-in-tree in contrib,
  no `%fetch`, catalogs in `catalogs/` subdirectory, generated `strings.h`, ocore as link
  library, no x86_64 gate, contrib build without OCUpdate proposed.
- Ports PR #28 closed; owner pointed back to contrib.
- Owner agreed to contrib with sources in tree; new contrib PR not yet opened.
- Until destination is settled, icon push upstream is on hold.
