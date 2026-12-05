# Phase 7 slice 1: large transcripts

> Source: project work log (this repository): tests/unit/test_big.c, ocore/src/oc_store.c, Makefile, ci/aros-test.sh; runs on the host, the QEMU lane and the Dell
> Collected: 2026-12-05
> Published: 2026-12-05

## Test

- `tests/unit/test_big.c` (`test_big [N]`, N 10000, small run N/10): a session built from events.
  - messages: N assistant messages, each `session.step.started`, `session.text.started`, 3 `session.text.delta`, `session.text.ended`;
  - parts: one assistant message with N text parts (`text.started` with `ordinal`, a delta, `text.ended`);
  - each followed by `oc_view_transcript`. Checks: all messages and parts kept, the last message shown, and 10x the work in under 30x the time (times under 200 ms always pass).
- Added to `make test`, to `make aros` (`build/aros/tests/test_big`, also in `build/aros-dell`) and to `ci/aros-test.sh` (now 7 programs).

## Found (host, before the change)

- `messages: store 1000 in 47 ms, 10000 in 4832 ms`; `FAIL ... store: 10000 messages 4832 ms vs 1000 in 47 ms`.
- `parts: store 1000 in 20 ms, 10000 in 1664 ms`; `FAIL ... store: 10000 parts 1664 ms vs 1000 in 20 ms`.
- The view was not the problem: `view 12903 bytes in 0 ms, 138903 bytes in 2 ms`.
- gprof: `count_parts` 22000 calls, `jstr` 203067030 calls, `content` 101099000 calls, `find_id` 110004 calls.
- Causes: `find_id` searched each message list from the start, so every event for the newest message and every new message (`insert_message` checks for a duplicate) scanned the whole transcript; `session.text.started` counted all parts of the message (`count_parts`) to drop repeats.

## Change (oc_store.c)

- `find_id` searches from the end (ids are unique in each list).
- A transcript index per session (`ix`: message id -> position), valid while the transcript is the same array with the same length; `tfind()` looks up through it (rebuilding when needed and checking the found id), `tappend()` appends and keeps it. Dropped when the transcript is replaced, freed or the session deleted.
- `count_parts` keeps running counts of text and reasoning parts for the last content array (held with a reference; parts are only appended).
- After `find_id` alone: `messages: ... 10000 in 1310 ms` (still failing). After the index: `messages: store 1000 in 8 ms, 10000 in 83 ms`. After the part counts: `parts: store 1000 in 4 ms, 10000 in 38 ms`; `PASS big: 7 checks, 0 failure(s)`.
- The store oracle is unchanged: `PASS store: 5 checks, 0 failure(s)`. All host tests pass; ASan/UBSan with N=2000: `PASS big: 7 checks, 0 failure(s)`. Gates: `PASS gates: 24 file(s), r12=0, libpthread absent` (both builds).

## AROS

- QEMU lane: `messages: store 1000 in 20 ms, 10000 in 520 ms`; `parts: store 1000 in 0 ms, 10000 in 140 ms`; `PASS aros-test (qemu): 7/7 programs`.
- Dell: `messages: store 1000 in 100 ms, 10000 in 1040 ms; view 12903 bytes in 0 ms, 138903 bytes in 20 ms`; `parts: store 1000 in 40 ms, 10000 in 500 ms`; `PASS aros-test (dell): 7/7 programs`.
- Dell, the same test linked with the previous `oc_store.c` (HEAD): `messages: store 1000 in 840 ms, 10000 in 79680 ms`; `parts: store 1000 in 140 ms, 10000 in 10900 ms`; the run took 91813 ms.

## Not covered yet

- The Zune transcript class (`app/aros/transcript.c`) with a 10000-message text; `has_live_tool()` scans every part of the transcript once per finished turn; `tool_part()` scans the parts of one message for a new tool id.
