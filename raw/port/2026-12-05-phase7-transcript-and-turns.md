# Phase 7 slice 2: the Zune transcript and turn ends

> Source: project work log (this repository): tests/unit/test_big.c, tests/aros/trbig.c, ocore/src/oc_store.c, ci/aros-test.sh, Makefile; runs on the host, the QEMU lane and the Dell
> Collected: 2026-12-05
> Published: 2026-12-05

## Turns

- `test_big` gained a third case: N turns, each `session.execution.started`, a step with one tool call (`tool.input.started`, `tool.called`, `tool.success`) and one text part, then `session.execution.succeeded`; the store's reads are dropped.
- Host, before: `turns: store 1000 in 112 ms, 10000 in 10482 ms`; `FAIL tests/unit/test_big.c:163: store: 10000 turns 10482 ms vs 1000 in 112 ms`.
- gprof: `has_live_tool` 60.4% (11000 calls from `on_execution_ended`), with 505055000 `jstr` calls. It looks at every part of every message once per finished turn. Upstream cli-rs does the same (`has_live_tool` in `crates/store/src/messages.rs`: "True when a loaded assistant message still has a streaming or running tool.").
- Change: the same answer, but messages already found without a live tool are skipped. `lw` counts them; `message()` lowers it to any message it returns (events change messages only through it), a message read (`OC_READ_MESSAGE`) lowers it to the message it replaces, and it starts over whenever the transcript index is rebuilt (another array, or a length change outside `tappend`).
- Host, after: `turns: store 1000 in 12 ms, 10000 in 132 ms`. A new check in `test_big` (a streaming tool in the first message; head read at each turn end while it streams, none after it fails, one again after a new tool starts in a message already scanned) passes with the new store and with the previous `oc_store.c`. `PASS big: 15 checks, 0 failure(s)`; store oracle `PASS store: 5 checks, 0 failure(s)`; ASan/UBSan with N=2000 passes.
- QEMU lane: `turns: store 1000 in 40 ms, 10000 in 1080 ms`; Dell: `turns: store 1000 in 160 ms, 10000 in 1660 ms; view 50793 bytes in 0 ms, 527793 bytes in 40 ms`. `PASS aros-test (qemu): 7/7 programs`, `PASS aros-test (dell): 7/7 programs`.

## Zune transcript (trbig)

- `tests/aros/trbig.c` (built by `make aros` into `tests/trbig`): opens a window with the transcript class and a scrollbar, builds a session of N turns (default 10000) and a streaming message, and times what `refresh_transcript` does: the first fill (view + `MUIM_Transcript_Set` + layout + draw), 50 streamed deltas each followed by view + Set, and scrolling to the top, middle and bottom. It passes when the last delta shows and an update at N takes under 10x the time at N/10, or under 60 ms.
- Dell: `1000 turns: first 20 ms, update 17.6 ms, scroll 6.7 ms; 75985 bytes 77091 px 8004 lines, laid 8103 in 52`; `10000 turns: first 40 ms, update 44.0 ms, scroll 6.7 ms; 777985 bytes 770091 px 80004 lines, laid 80204 in 103`; `PASS trbig`.
- QEMU lane: `1000 turns: first 0 ms, update 2.0 ms, ...`; `10000 turns: first 80 ms, update 52.4 ms, scroll 0.0 ms; 777985 bytes 770091 px 80004 lines, laid 80204 in 103`; `PASS trbig` (under 60 ms; the ratio is 26x).
- Each update renders the whole transcript again (view, codeset conversion, compare); layout is redone only from the first changed line (`laid 80204` lines over all fills).

## Not covered

- `tool_part()` still scans one message's parts for a new tool id (many tools in one step).
