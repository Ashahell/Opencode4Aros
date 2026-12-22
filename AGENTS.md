# Agent instructions — Opencode4Aros (OpenCode client and worker for AROS)

## AROS architecture guardrails

This is an AROS project, so the shared AROS architecture guardrails apply to
every agent working here (Claude, OpenCode, Basalt dispatches).

- Load the `aros-architecture` skill (`~/.agents/skills/aros-architecture/SKILL.md`,
  also in `~/.claude/skills/`) before designing anything that touches AROS
  drivers, HIDDs, devices, libraries, loading, environment switches or public
  interfaces. Before choosing a design, write down how upstream AROS already
  does it, with file:line on current upstream master.
- Check new or changed AROS code with
  `python3 ~/.agents/skills/aros-architecture/archguard.py --src <dir>`.
- Lint every AROS binary you build (library, device, HIDD, program) with
  `python3 -I ~/.agents/skills/aros-architecture/aros_lint.py <binary>` (add
  `--src <dir>` for the source checks). It must report 0 ERR before the binary
  goes on an ISO, to a guest, or into a commit.
- Before any upstream AROS patch, PR, issue or comment: `archguard.py <diff>
  --description <body>` must exit 0, and the owner approves the send. A new
  loading, registration or selection mechanism is discussed with the AROS core
  developers first, never sent as a patch.
- Never make the guard pass by editing it. The rules and their sources are in
  the skill's `rules.md`. The canonical copy is `tools/archguard/` in the
  Vulkan4AROS repo; change it there.

Why: Vulkan4AROS PR #2868 was closed at the maintainer's request on 2026-12-22
because it added a second way to load a driver beside the one AROS has.
