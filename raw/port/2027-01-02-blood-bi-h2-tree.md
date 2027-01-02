# Harness2 tree decisions in Blood (bi), 2027-01-02

Wired the pure halves of `h2/h2_tree.c` into new
`blood/bi.blood`, following the established decision pattern
(Blood export over byte cores, size-first, `glue_*.c`
presenting the C signature with trap check under `ocb_lock`,
`#ifndef OC_BLOOD` on the C function):

- `chars` — code-point count.
- `normalize` — `h2_normalize_rel` (strip, `\` -> `/`, reject
  leading `/` and `..` parts, drop `./` and edge slashes).
- `allowed` — `h2_is_allowed` over the surface patterns
  (always_on list, skill, skill script, subagent, script,
  plugin), packed u32-LE string list from the C side.
- `frontmatter` — `h2_frontmatter` (first 600 characters,
  `^key:\s*(.+)$` at a line start).

Glue: `blood/glue_tree.c` (in `libocbglue.a`); C originals
guarded in `h2/h2_tree.c`. `fm_value` / `fm_has` / `fm_word`
stay in C for `h2_autotrigger` / `h2_validate`; JSON census,
file walking and validation stay in C. `test_h2_tree` /
`test_h2_oc` rules gained `$(BLOOD_TEST)` / `$(BLOOD_LINK)`;
AROS h2 builds keep the C originals.

Verified: `blood test` 157 pass, `make BLOOD=1 test` rc 0,
`make test` rc 0, `blood/aros.sh aros-x86_64-dell` PASS.
Golden `h2_tree` 56 checks and `h2_oc` 42 checks pass
under Blood.
