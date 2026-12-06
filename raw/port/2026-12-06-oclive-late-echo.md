# oclive: late WebSocket echoes reported apart from lost ones

> Source: project work log (this session)
> Collected: 2026-12-06
> Published: 2026-12-06

- Why: in the 24 h QEMU soak two lines missed their 5 s and counted as failed; oclive could not tell a slow echo from a lost one.
- Change (`tests/live/oclive.c`): a line that misses its 5 s is watched for 120 s more (`OCLIVE_WS_LATE_MS`). If it comes back: `ws: line N came back late (X ms)`; it does not fail the run. If not: `ws: line N lost (no echo in S s)`; it stays failed. The summary is `ws: A of B lines echoed, L late (max X ms), F failed`; PASS needs on-time plus late lines to equal lines sent.
- Test hook: `OCLIVE_WS_SHELL` replaces `cat` on the server's PTY. `tests/live/ws-slow.sh [DROP]` holds line 3 for 7 s and never echoes line DROP; terminal echo is off.
- `make test-live` runs it with DROP 5 and `OCLIVE_WS_LATE_MS=8000`: `PASS oclive late/lost`. Without DROP on the host: `PASS oclive: 4 checks, 0 failed, stream connected, ws 3/4, 1 late`.
- QEMU lane, `make aros` build (gates: `PASS gates: 30 file(s), r12=0, libpthread absent`):
  - 60 s normal run: `ws: 11 of 11 lines echoed, 0 late (max 0 ms), 0 failed`, `PASS oclive: 11 checks, 0 failed, stream connected, ws 11/11`.
  - Late/lost run: `ws: line 3 came back late (7034 ms)`, `ws: line 5 lost (no echo in 8 s)`, `FAIL oclive: 7 checks, 0 failed, stream connected, ws 5/7, 1 late`.
