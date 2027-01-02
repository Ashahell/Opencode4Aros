# Zune GUI decisions wired, 2027-01-02

The pure decisions of the Zune GUI are now in the new
`blood/bg.blood` and wired through `blood/glue_gui.c` under
`OC_BLOOD`: the UTF-8 incomplete-tail trim in `app/aros/cs.c`,
the block classification and word-wrap rule in
`app/aros/transcript.c`, the cell background/sign/numbering rule
in `app/aros/diffview.c`, and the @word rule in
`app/aros/opencode.c`. MUI drawing, fonts and codesets stay in
C; the c-parser (plain) build keeps the C originals and still
byte-matches the Makefile app after `make aros-dell`.

Verified: `blood test` 147 pass, `make BLOOD=1 test` and
`make test` pass, `blood/aros.sh aros-x86_64-dell` PASS (7
programs, `aros_lint` 0 ERR). Nothing was run on the Dell in
this pass. Remaining C: the GUI's MUI event/pump code, `h2/*`
harness, and the AROS-specific TLS/crash glue.
