# Harness2 fnmatch and leak problem in Blood (hc), 2027-01-02

Wired `h2_fnmatch` and `h2_leak_problem` into new
`blood/hc.blood`, following the established decision pattern
(Blood export over byte cores, size-first, `glue_*.c`
presenting the C signature with trap check under `ocb_lock`,
`#ifndef OC_BLOOD` on the C function). fnmatch is recursive
over code points (`*` crosses `/`, `[seq]` / `[!seq]` classes
with literal leading `]`, unclosed `[` literal). The leak
problem packs the file keys and globs (u32-LE count +
length-prefixed strings); Blood sorts keys byte-wise, applies
`norm_glob` and `*/pat`, and lists the first 8 hits. The
JSON tree building stays in C. Glue: `blood/glue_context.c`
(in `libocbglue.a`); C originals guarded in
`h2/h2_context.c`.

Verified: `blood test` 161 pass, `make BLOOD=1 test` rc 0,
`make test` rc 0, `blood/aros.sh aros-x86_64-dell` PASS;
golden `h2_core` 106 checks pass under Blood.
