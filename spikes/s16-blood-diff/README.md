# s16: the diff module in Blood

`bd.blood` is a twin of `app/oc_diff.c` (a unified patch, or plain text, as rows and
side-by-side pairs, the C's quirks kept); `glue.c` presents the unchanged `oc_diff.h`
interface on top of the Blood static library. `difftest` compares the two on the fuzz
corpus, the unit-test texts and 100000 generated patches; `bench` times C, glue+Blood,
and the Blood call alone. Result: identical output (101287 inputs, 0 differences) on Linux
and AROS; through the glue about as fast as the C on AROS (0.92x to 1.09x, QEMU) and slower on
Linux (1.37x to 14.58x). `./build.sh` runs everything on Linux and builds the AROS programs into
`build/s16/aros`. Records: `raw/port/2026-12-29-blood-diff-spike.md` and `...-aros-run.md`.
