# apidiff compares inline fields all the way down

> Source: project work log, 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

Closes the gap recorded in `2026-12-29-apidiff-open-unions.md`.

- **Now compared:** inline objects, enums, arrays, maps and union alternatives at any depth, and what an operation says
  inline: parameters, request body, responses. A report line says where: `session.step.started: field data.x removed`.
- **Any other difference** (a pattern, a limit, a constant) counts as breaking; titles, descriptions, examples and
  deprecation marks are ignored, and a changed default is additive.
- **Careful on purpose:** the tool does not know which side sends a field. A new required field in a reply counts as breaking, as before.

## Proof

- 3 new tests in `tests/tools/test_apidiff.py`; all 3 fail on the previous version. All 23 tool tests pass.
- Deliberate breaks: in the v2.4.5 API, every field, type, enum value, reference and union alternative reachable from
  `bound.txt` was changed or removed, one at a time.

| | Breaks tried | Not reported |
|---|---|---|
| previous version, schemas only | 5723 | 1807 |
| new version, schemas and operations | 6528 | 0 |

- 926 harmless additions were tried too. 24 are called breaking: 18 new values of the `type` tag of a union
  alternative, and 6 in the `x-effect-stream` part of the event stream, which is compared as a whole.

## v2.4.5 to v2.6.7

143 additive, 14 breaking, 2 bound, exit 1. The 2 are `Config.InfoEncoded: field experimental.google_ai_plan removed` and
`experimental.mcp_skills removed`. They are real removals, and harmless here: the client fetches `/api/config`, but no
client source mentions either setting. `ci/upstream.sh` stops on them, because it has no way to accept a reviewed break.
