# oc_ws_url wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

Wiring `blood/bw.blood` into the app build, following the existing glue pattern: `bw_url` export over a u32-LE length-packed query buffer, `blood/glue_ws.c` presenting `oc_ws_url` (pack pairs, size first, trap checked under the lock), and `oc_ws_url` left out of `ocore/src/oc_ws.c` under `OC_BLOOD` — socket code untouched. `blood/aros.sh` builds a `-DOC_BLOOD oc_ws.o` before `libocore` so `glue_ws` is the only definition, and checks `bw_url` / `oc_ws_url` exactly once.

Also fixed in this batch: `blood/bd.blood`'s FFI layer now parses `[u8]` directly instead of converting through `into_str_lossy`, which expanded invalid UTF-8 and pushed row offsets past the buffer — `make BLOOD=1 fuzz-replay` crashed on the committed diff corpus. `parse`/`text` delegate to the byte core.

Verification: `cd blood && blood test` passes (100 tests); `make BLOOD=1 test` passes; `make test` passes; `tests/net/run.sh build/host-blood/test_ws` passes (24 checks). Committed on branch `blood` as `6b0507d` (bd) and `e608e8b` (bw wiring).
