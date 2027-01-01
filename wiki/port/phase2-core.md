# Phase 2 Core (ocore-c)

> Sources: project work log, 2026-12-02
> Raw: [Phase 2 work log](../../raw/port/2026-12-02-phase2-log.md); [Upstream v2.4.5](../../raw/port/2026-12-05-upstream-v2.4.5.md); [release 1.0.5 prepared](../../raw/port/2027-01-01-release-1.0.5-prepared.md)
> Updated: 2027-01-01

## Summary

Phase 2 builds the C client core: event store, SSE handling, a network task, a public facade and local settings. The store matches upstream's language-neutral fold oracle exactly. The core runs live against a real server on Linux and on AROS (QEMU). On the way, the live tests found an AROSTCP receive-window bug and a store race; both are fixed.

## Parts

| Part | File | State |
|---|---|---|
| Store | `ocore/src/oc_store.c` | Port of the cli-rs store fold. Oracle: 224 cases, 5047 fields, 0 differ, 2 allowed by upstream deviations (upstream v2.4.5 fixtures, 2026-12-05: 226 cases, 5092 fields, 0 differ). |
| SSE | `ocore/src/oc_sse.c` | Parser, batch queue with delta merging, connection policy with upstream's numbers. `PASS sse: 134 checks`. |
| Network task | `ocore/src/oc_net.c`, `oc_sys.c` | One task owns curl multi and every socket. Async queue + notify, blocking call, transport for the generated API. `PASS net: 20 checks`, clean under ThreadSanitizer. |
| Facade | `ocore/include/ocore.h`, `ocore.c` | `oc_init`, `oc_connect`, `oc_events_signal`, `oc_pump`, `oc_send`, `oc_api`, `oc_free`; `oc_pair` in oc_net.h. `PASS core: 8 checks`. |
| Local settings | `ocore/src/oc_local.c` | `ENVARC:OpenCode/client.json`, mirrored to `ENV:`; atomic save. |
| WebSocket | `ocore/src/oc_ws.c` | One socket per task, two bounded queues, ported from cli-rs `ws.rs`. `PASS ws: 24 checks` (ASan, ThreadSanitizer). Live PTY echo on the Dell and QEMU: 119 of 119 lines in 600 s. |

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

A later crash of the same kind: a permission request or a tool event without an `id` compared the missing id against a string, and the client stopped. Two missing NULL checks in `oc_store.c` (commit a5845b0); the regression test in `tests/unit/test_store.c` crashes without them. Shipped in 1.0.5.

## Live harness

- `tests/live/oclive.c` (Linux and AROS) runs oc_net with the store against a server. After each quiet period it compares the store with `GET /api/session`: presence, title and project.
- `time.updated` is not compared, because no event carries it.
- `tests/live/drive.py` makes the server-side activity: create, rename, synthetic inbox message, delete.
- `make test-live` runs both against a throwaway local server.
- QEMU (e1000), 120 s: 22 checks, 0 failed, 0 reconnects.
- QEMU (rtl8139), 1 h soak: 5455 events, 673 checks, 0 failed, 0 reconnects; driver 5382 operations, 0 errors. `live-delta=-445264` bytes; after free, memory is above the first sample.

## System crash over e1000 (R14)

Two 1 h soaks over e1000 on the QEMU lane stopped after 5-10 minutes. A memory dump showed `[Kernel:TLSF] free-list corruption` and a Software Failure in bsdsocket.library, raised in an e1000.device allocation inside a software interrupt.

- The lane's driver (`e1000.device 1.2 (09/15/26)`) allocates one buffer per outgoing frame in its Tx soft interrupt and frees it from the hardware interrupt handler. The free races task allocations.
- Upstream fixed this in PR #2378. The lane now runs a build with Tx buffers preallocated at ring setup.
- With it, a 1 h e1000 soak passed: 674 checks, 0 failed, 0 reconnects.

## Dell crash: struct layout (R15)

oclive crashed the Dell at start. A QEMU copy of the Dell's own stick (`ci/dell-lane.sh`, 4 CPUs, serial debug) reproduced it: `PutMsg` through a NULL list, called from `oc_task_start`.

- Our ABI v1 SDK still has `tc_SpinLock` in `struct Task`; the Dell's SMP master kernel does not. Every `struct Process` field after `pr_Task` is 128 bytes off: `pr_MsgPort compiled 304, runtime 176`.
- The SDK's C startup has the same problem: started with `Run`, it misreads `pr_CLI` and waits on the wrong port.
- Fixes: `oc_sys.c` passes the task through `NP_UserData` and reads no `struct Process` field. Dell binaries are built against an SDK with the Dell's layout (`ci/sdk-freeze-dell.sh`, `make aros-dell`).
- On the Dell twin, 600 s with load: 112 checks, 0 failed, no crash. On the real Dell, the same 600 s run: 112 checks, 0 failed, 888 driver operations with 0 errors; layoutprobe PASS (pr_MsgPort at 176).

## WebSocket (oc_ws)

- Each socket runs on its own task: on AROS a curl socket belongs to the task whose bsdsocket base opened it. The owner sends and takes through two bounded queues; a full incoming queue stops reading, so a slow owner slows the server instead of filling memory.
- Incoming ends with exactly one CLOSED or FAILED. A stream that ends without a close frame counts as closed, as in cli-rs.
- curl's automatic pong stayed in curl's send buffer until the next send, so a server ping went unanswered. oc_ws turns it off (`CURLWS_NOAUTOPONG`) and answers pings itself.
- The PTY socket's first frame is binary and starts with a NUL byte; read its payload as bytes.
- oclive keeps a PTY socket open beside the event stream and sends a line every 5 s. 600 s under load: 119 of 119 lines echoed on the real Dell and on QEMU over e1000, with 112 store checks and 0 failed on each.

## Hangs still open

- One early QEMU run hung the agent, before the window fix. It has not happened again.
- The Dell wedges were R15 (struct layout), fixed and verified on the Dell twin.

## See Also

- [bsdsocket.library and the TCP/IP Stack on AROS](../aros/bsdsocket-and-tcpip-stack.md)
- [Phase 1 Foundations](phase1-foundations.md)
- [All-C Client Design](c-client-design.md)
- [Risks and Open Questions](risks-and-open-questions.md)
- [Gate G2 Report](gate-g2-report.md)
- [Phase 7 Hardening](phase7-hardening.md)
