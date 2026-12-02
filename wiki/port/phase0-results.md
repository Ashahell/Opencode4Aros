# Phase 0 Results

> Sources: project spike runs, 2026-12-02
> Raw: [Phase 0 spike log](../../raw/port/2026-12-02-phase0-spike-log.md)
> Updated: 2026-12-02

## Overview

The all-C client stack (curl + OpenSSL + jansson + generated `ocore-c`) talks to a live OpenCode 2.4.3 server from AROS: typed HTTP calls, Basic auth, the pty WebSocket, the SSE event stream and the Noise machine link all work, on QEMU and on real hardware (Dell E6320). Zune rendering of streamed UTF-8 Markdown passes on both. Gate verdict: [Gate G0 Report](gate-g0-report.md).

## Spike status

| Spike | QEMU lane | Dell E6320 |
|---|---|---|
| S0.1 toolchain | pass (clang ABI v1) | n/a |
| S0.2 HTTP + auth | pass | pass |
| S0.3 SSE | 30 s pass; 10 min not run | 10 min pass (9 events, 41 heartbeats, 0 bad) |
| S0.4 WebSocket | pass | pass |
| S0.5 ocgen | pass (Linux + AROS compile) | n/a |
| S0.6 Noise | vectors pass; live link slow (rtl8139/slirp) | vectors + live join/reconnect pass |
| S0.7 Zune | pass with codesets + outline fonts (577/577 bytes, 117 draws) after a fix in the test; underscores in Vera Mono do not show | pass with codesets + outline fonts (577/577 bytes, 117 draws), started directly |

## Fixes the port needs

- Do not link libpthread: the guest's stdc.library may lack `__stdc_set_taskexit`, which SDK libpthread calls before `main`. `oc_aros_tls.c` replaces the few pthread calls curl makes.
- curl on AROSTCP: disable `SO_NOSIGPIPE`; keep contrib's non-blocking sockets (blocking sockets stop curl's timeouts).
- Freeze the SDK inside the project (`ci/sdk-freeze.sh`); shared trees get rebuilt by other projects.
- Machine links need `OPENCODE_FLAGS=machines` on the server.
- QEMU lanes should use e1000 as the plan says; the rtl8139 + slirp lane delivered small WebSocket messages in pieces over seconds.
- On the Dell (Kickstart 51.51), programs built with our toolchain crash in startup when launched with `Run` (Software Failure in exec `Remove()` before `main`); `C:Echo` under `Run` works, and the same binaries run directly work. Until that is fixed, launch our binaries directly, not with `Run`.
- Free text with the allocator that made it: the S0.7 crash was the transcript test freeing an `AllocVec` buffer (empty line) with `CodesetsFreeA`. codesets.library itself converted every streamed prefix correctly.

## See Also

- [Porting strategy](porting-strategy.md)
- [Risks and open questions](risks-and-open-questions.md)
- [Machine Link Protocol](../opencode/machine-link-protocol.md)
