# Harness2 unified diff in Blood (hd), 2027-01-02

Wired `h2_unified_diff` into new `blood/hd.blood`, following
the established decision pattern (Blood export over byte
cores, size-first, `glue_*.c` presenting the C signature with
trap check under `ocb_lock`, `#ifndef OC_BLOOD` on the C
function). The whole CPython difflib port is in Blood:
`splitlines` (keepends), the b2j hash table with autojunk
popular-line dropping (nb >= 200), `longest` with the
j2len/newlen swap, opcode collapsing, and grouped unified
output with n=3 context. Glue: `blood/glue_hdiff.c` (in
`libocbglue.a`); all of `h2/h2_diff.c` guarded under
`OC_BLOOD`. Findings: Blood traps on integer overflow, so
`hash_line` needs `@overflow(wrap)` (FNV-1a wraps in C) and
`i - k + 1` must be written `i + 1 - k` (left-to-right
evaluation underflows first).

Verified: `blood test` 163 pass, `blood check` ok,
`make BLOOD=1 test` rc 0, `make test` rc 0,
`blood/aros.sh aros-x86_64-dell` PASS; golden `h2_select`
222 checks pass under Blood.
