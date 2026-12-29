# apidiff: a new name in an open union is not a break

> Source: project work log, 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

Follows `2026-12-29-bound-api-list.md`, which left one false alarm open: `apidiff.py` counted `Model.Type` as broken in
v2.6.7 and exited with 1, which stops `ci/upstream.sh`.

- **Cause:** `Model.Type` is a union of an enum and a plain string. The tool compared whole alternatives, so one more
  name in the enum looked like one alternative removed and one added.
- **Fix:** in a union that also takes any string, names are compared one by one. An added name is additive. A removed name,
  the loss of the plain string, or the loss of another alternative is still breaking.
- **Tests:** 4 new cases in `tests/tools/test_apidiff.py`; 3 of them fail on the old code. The fourth (losing the plain
  string) passes on both and guards the fix.
- **v2.4.5 to v2.6.7 now:** 106 additive, 9 breaking, 0 bound, exit 0. The only difference in the report is `Model.Type`.

## A gap in apidiff.py, found while reading it, not fixed

For a field present in both versions the tool compares only the kind (string, object, reference). Changes inside an inline
field are not reported: a value removed from an inline enum, or a field removed from an inline object such as an event's
`data`. Parameters and responses written inline in an operation have the same gap.

For v2.4.5 to v2.6.7 this was checked with a one-off full comparison of everything reachable from the bound list. All
unseen changes are additions, apart from two removed experimental settings in `Config.InfoEncoded` (`google_ai_plan`,
`mcp_skills`). No client source mentions either.
