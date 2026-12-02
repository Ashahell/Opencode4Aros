# Phase 2 Core (ocore-c)

> Sources: project work log, 2026-12-02
> Raw: [Phase 2 work log](../../raw/port/2026-12-02-phase2-log.md)
> Updated: 2026-12-02

## Summary

Phase 2 builds the C client core: event store, SSE handling, a network task, a public facade and local settings. The store matches upstream's language-neutral fold oracle exactly. The core runs live against a real server on Linux and on AROS (QEMU). On the way, the live tests found an AROSTCP receive-window bug and a store race; both are fixed.

## Parts

| Part | File | State |
|---|---|---|
| Store | `ocore/src/oc_store.c` | Port of the cli-rs store fold. Oracle: 224 cases, 5047 fields, 0 differ, 2 allowed by upstream deviations. |
| SSE | `ocore/src/oc_sse.c` | Parser, batch queue with delta merging, connection policy with upstream's numbers. `PASS sse: 134 checks`. |
| Network task | `ocore/src/oc_net.c`, `oc_sys.c` | One task owns curl multi and every socket. Async queue + notify, blocking call, transport for the generated API. `PASS net: 20 checks`, clean under ThreadSanitizer. |
| Facade | `ocore/include/ocore.h`, `ocore.c` | `oc_init`, `oc_connect`, `oc_events_signal`, `oc_pump`, `oc_send`, `oc_api`, `oc_free`; `oc_pair` in oc_net.h. `PASS core: 8 checks`. |
| Local settings | `ocore/src/oc_local.c` | `ENVARC:OpenCode/client.json`, mirrored to `ENV:`; atomic save. |
| WebSocket | `oc_ws` | Not started. |

Not ported from the upstream store: multiple locations, optimistic creation and prompt admission, older pages, jobs, tool-file-data dropping.

## Request safety

oc_net sorts failures so the caller knows what may be resent:
- ECONNECT: never sent (resolve or connect failed). Safe to send again.
- EMAYBE: may have reached the server (timeout, dropped connection). Never resent.
- EAUTH: 401. Also sets `auth_failed`, so the owner can find the server or its password again (`oc_net_set_auth`).

## AROSTCP receive window

On QEMU's user network every response over ~300 bytes took about 5 s, and the event stream kept reconnecting.

- The cause is the TCP stack, not the wait loop: curl's own poll and `WaitSelect` with or without a signal mask behaved the same.
- A packet dump showed the guest offers window scaling, and SLIRP does not accept it.
- AROSTCP then advertises a 328-byte window, then 0, and never sends a window update. The server waits for its persist probe.
- AROSTCP's default receive buffer is 128 KiB. A 32768-byte `SO_RCVBUF` avoids scaling: the same GET took 3 ms. 65535 still failed.

oc_net sets 32768 on AROS. A peer that does accept scaling (Linux on the LAN) may not show the bug; the real fix belongs in AROSTCP. See R13 in [Risks and Open Questions](risks-and-open-questions.md).

## Store race found live

The store could lose a rename. A `session.renamed` that arrived while a session read was in flight was overwritten by the read's older title. Upstream applies a live title only after the read completes; the C store now does the same. A regression test covers it.

The store fuzzer also found two crashes on malformed events: a session event without an id, and a read for an empty id. Both are fixed.

## Live harness

- `tests/live/oclive.c` (Linux and AROS) runs oc_net with the store against a server. After each quiet period it compares the store with `GET /api/session`: presence, title and project.
- `time.updated` is not compared, because no event carries it.
- `tests/live/drive.py` makes the server-side activity: create, rename, synthetic inbox message, delete.
- `make test-live` runs both against a throwaway local server.
- QEMU (e1000), 120 s: 22 checks, 0 failed, 0 reconnects.
- QEMU (rtl8139), 1 h soak: 5455 events, 673 checks, 0 failed, 0 reconnects; driver 5382 operations, 0 errors. `live-delta=-445264` bytes; after free, memory is above the first sample.

## System crash over e1000

Two 1 h soaks over e1000 stopped after 5-10 minutes. A memory dump of the halted guest showed `[Kernel:TLSF] free-list corruption` and a Software Failure in bsdsocket.library, raised in an e1000.device allocation inside a software interrupt. A freed system block had been overwritten.

The same load over rtl8139 ran the full hour clean. The fault points at e1000.device on 2 CPUs, not at ocore. See R14 in [Risks and Open Questions](risks-and-open-questions.md).

## Hangs still open

- One early QEMU run hung the agent, before the window fix. It has not happened again.
- On the Dell, oclive wedged the machine twice with an empty Software Failure requester. Loading, C startup, curl/OpenSSL, the clock and the trace writer each pass alone. The crash matches R14 if the Dell uses e1000.device; not yet confirmed.

## See Also

- [Phase 1 Foundations](phase1-foundations.md)
- [All-C Client Design](c-client-design.md)
- [Risks and Open Questions](risks-and-open-questions.md)
