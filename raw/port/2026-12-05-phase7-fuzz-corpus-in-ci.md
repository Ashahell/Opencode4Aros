# Phase 7 slice 5: fuzz corpus in CI

> Source: project work log (this session)
> Collected: 2026-12-05
> Published: 2026-12-05

## Before

- Five libFuzzer targets since Phases 1-2: `fuzz_event`, `fuzz_link`, `fuzz_decode`, `fuzz_sse`, `fuzz_store`. `make fuzz` ran them by hand (clang); the corpus lived only in `build/host/corpus` (84M, uncommitted). Nothing ran them in CI.

## Changes

- Five new targets for other input that comes from the network or the home:
  - `fuzz_update`: the update feed (`oc_update_parse`, the signed message, `oc_update_verify`) and version strings (`oc_version_cmp`, `oc_update_host_check`).
  - `fuzz_lha`: `oc_lha_unpack` (headers, CRCs, the lh5 decoder, name checks). It writes files, so `make fuzz` runs it inside bwrap (`--ro-bind / /`, tmpfs `/tmp`, only `build/host` writable); the harness aborts if anything appears next to the output folder.
  - `fuzz_diff`: `oc_diff_parse` and `oc_diff_text`, with row and pair indexes checked.
  - `fuzz_view`: every view in `app/oc_view.c` that takes server JSON (transcript, tools, status, permission, lists) and the form functions.
  - `fuzz_mfs`: the worker's path mapping (`oc_mfs_native`, `oc_mfs_posix`) and base64.
- Not fuzzed: WebSocket framing is curl's (`curl_ws_recv`), not ours; `oc_mfs_call` does real file operations.
- `tests/fuzz/corpus/<target>`: the committed corpus, minimized with `-merge=1` (`make fuzz-merge`). Seeds for the new targets in `tests/fuzz/seed/`: the update fixtures (feed, `lh5.lha`, `app-v2.lha`), a patch, response bodies from `tests/fixtures/server-v2.json`, the form and transcript from `test_view.c`.
- `tests/fuzz/replay.c` runs a target over a folder without libFuzzer, built with the host compiler and ASan/UBSan. `make test` runs `make fuzz-replay` (all ten targets, leak checks on).
- `make fuzz` copies the committed corpus to `build/host/corpus`, runs each target `FUZZ_SECS` seconds, puts crash, timeout, leak and OOM inputs in `build/host/fuzz-crash`, and ends with `PASS fuzz` or `FAIL fuzz`.
- `ci/upstream.sh` (the daily upstream job and every release from it) runs `make fuzz FUZZ_SECS=${FUZZ_SECS:-60}` after `make test`: new upstream specs change the generated decoders.

## Results

- Minimizing the old corpus: event 1087, link 11, decode 747, sse 189, store 441 inputs.
- `make fuzz FUZZ_SECS=120`, all ten targets: `PASS fuzz: 10 targets, 120 s each`. Executions: event 22547065, link 2336234, decode 2195274, sse 11112109, store 1420733, update 32961817, diff 12385814, view 6287277, mfs 42130576, lha 155582.
- `make fuzz FUZZ_T="update diff view mfs lha" FUZZ_SECS=600`: `PASS fuzz: 5 targets, 600 s each`. Executions: update 150074202, diff 61152544, view 12143378, mfs 139136049, lha 578033. No crash, leak or timeout.
- After `make fuzz-merge`: event 1166, link 11, decode 1100, sse 196, store 447, update 78, lha 182, diff 140, view 465, mfs 110 inputs; 3895 files, 3167594 bytes.
- `make fuzz-replay` takes 497 ms; `make test` passes with it.
- The bwrap sandbox: writing to `$HOME` or the source tree gives `Read-only file system`.
