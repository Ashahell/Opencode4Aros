# A list of reviewed upstream breaks

> Source: project work log, 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

Follows `2026-12-29-apidiff-inline-fields.md`: `ci/upstream.sh` stopped at v2.6.7 on two harmless removals and had no way
to accept them.

- **The list:** `tools/apidiff/reviewed.txt`, one line per break: `TAG | the break as apidiff.py prints it | reason`.
- **Scope:** an entry counts only for an update to exactly that tag and for exactly that line. Anything else still stops the script.
- **Still visible:** the report has a section "Breaking, reviewed and harmless", with the reasons. An entry that matches nothing
  gives a warning. A line without a reason is an error (exit 2).
- **First entries, both v2.6.7:** `Config.InfoEncoded: field experimental.google_ai_plan removed` and
  `Config.InfoEncoded: field experimental.mcp_skills removed`. Both are experimental host settings that no client source reads.
- **Tests:** 2 new cases in `tests/tools/test_apidiff.py`: another version, another break, and a second break beside a
  reviewed one all still exit with 1; a missing reason exits with 2.
- **Run:** `ci/upstream.sh v2.6.7 --check` passes: 143 additive, 14 breaking, 0 bound, 2 reviewed. `ocore/gen` would
  change by 4410 lines. The check changes nothing; the submodule is still at v2.4.5.
