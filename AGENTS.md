# Agent instructions — Opencode4Aros (OpenCode client and worker for AROS)

## Target: 64-bit AROS ABIv1 only

ABIv11 is no longer a target for this or any other AROS project (owner decision,
2026-12-22). Deadwood announced that ABIv11 stops as a full system release; v11
programs now run on ABIv1 through the "Eleven" add-on, which does not cover
drivers. Build, test and ship for ABIv1. Don't design for v11, provision for
it, gate on it, or count a v11-only result as evidence. The Dell E6320 lane has run ABIv1
since early December 2026; its older v11 results are history. Record:
`~/Work/projects/Vulkan4Aros/decisions/2026-12-22-abiv11-no-longer-a-target.md`.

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
