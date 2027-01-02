# Harness2 ledger check in Blood (hl), 2027-01-02

Wired `h2_ledger_check` into new `blood/hl.blood`, following
the established decision pattern (Blood export over byte
cores, size-first, `glue_*.c` presenting the C signature with
trap check under `ocb_lock`, `#ifndef OC_BLOOD` on the C
function). Entries cross packed (u32 count, then per entry
session, length-prefixed label, usd bits, cached, attempts);
Blood decides pass/fail, the sorted duplicate-label set and
the message text. Sums, `round6` rounding and
`h2_ledger_dict` stay in C. Glue: `blood/glue_ledger.c` (in
`libocbglue.a`); C original guarded in `h2/h2_ledger.c`
(helpers `labels`/`cmp_str` guarded with it).

Verified: `blood test` 159 pass, `make BLOOD=1 test` rc 0,
`make test` rc 0, `blood/aros.sh aros-x86_64-dell` PASS;
golden `h2_core` 106 checks pass under Blood.
