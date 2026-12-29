# s17: the event-stream parser in Blood

`bs.blood` is a twin of the parser in `ocore/src/oc_sse.c`; `glue.c` presents the unchanged
`oc_sse_*` parser interface on top of the Blood static library. The event queue and the
reconnect policy stay in C, and the app does not use this. `difftest` compares callbacks and
parser state after every chunk; `bench` times both. Result: identical on 140988 streams, on
Linux and AROS. In 1400-byte and 16 KB chunks Blood is faster than the C as it is today, but
only because it searches in bulk; a C version that does the same is faster still.

`./build.sh` runs every check on Linux and builds the AROS programs into `build/s17/aros`.
On AROS: `difftest CORPUS_DIR SEED_DIR` and `bench`. The 1 MB rows of `bench` take many
minutes there, because it compares the whole growing line after every one-byte chunk.
Record: `raw/port/2026-12-29-blood-sse-spike.md`.
