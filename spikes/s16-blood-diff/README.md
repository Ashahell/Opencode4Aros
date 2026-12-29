# s16: the diff module in Blood

`bd.blood` is a twin of `app/oc_diff.c` (a unified patch, or plain text, as rows and
side-by-side pairs, the C's quirks kept); `glue.c` presents the unchanged `oc_diff.h`
interface on top of the Blood static library. `difftest` compares the two on the fuzz
corpus, the unit-test texts and 100000 generated patches; `bench` times C, glue+Blood,
and the Blood call alone. Result: identical output (101287 inputs, 0 differences) on Linux
and AROS; through the glue 0.76x to 1.01x the C's time on AROS (QEMU) and 1.01x to 1.53x on
Linux. `./build.sh` runs everything on Linux and builds the AROS programs into
`build/s16/aros`. Records: `raw/port/2026-12-29-blood-diff-*.md`; the newest is `-library-search.md`.
