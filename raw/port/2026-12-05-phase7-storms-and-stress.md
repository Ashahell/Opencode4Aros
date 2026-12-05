# Phase 7 slice 3: reconnect storms and AROSTCP stress

> Source: project work log (this session)
> Collected: 2026-12-05
> Published: 2026-12-05

## Tools

- `tests/live/chaos.py LISTEN TARGET SECONDS [CALM]`: TCP proxy. Every 4-12 s (seed 7) one of: drop (close every connection), outage (drop, then accept-and-close new connections for 2-6 s), stall (stop forwarding for 3-8 s). No chaos in the last CALM seconds.
- `tests/live/storm.sh OCLIVE SECONDS`: throwaway server, drive.py on it directly (`DRIVE_PAUSE=8`), oclive with `OCLIVE_STORM=1` through the proxy. With `LISTEN` and `BASE` set it runs only the proxy and drive.py, for a client on another machine.
- `ci/vm-lane.sh`: writing seconds to `build/vm/storm.go` starts storm.sh inside the lane's namespace, proxy on :4097 (guest 10.0.3.2:4097).
- oclive storm mode: a dropped WebSocket is reopened (same PTY, new ticket); lost lines do not count. A store difference counts only across two checks on one unbroken stream (same reconnect count, stream up). The list is compared 1.5 s after it arrives, and the check is skipped if any event came in that window. PASS needs reconnects > 0, a reopened WebSocket, the last line echoed, and a clean last check with no reconnect after it.
- `tests/live/ocstress.c BASE PW ROUNDS [NETS [PER]]`: NETS oc_net tasks each send PER requests at once (session list, location, a 404), ROUNDS times.

## Findings

1. The first host storm (120 s) failed: a session deleted while the stream was down stayed in the store after reconnect, `differs: ses_... in the store, not on the server` for the rest of the run, `checks=22 failed=7`.
   - Upstream cli-rs on a reconnect `server.connected` calls `invalidate_all()` and its views read again; the fold oracle's requests for `server.connected@loaded` are only `GET /api/location...` and `GET /api/session/active`.
   - Our store only bumped its revision; the app never read the selected session again.
   - Fix: the store marks every session stale on a reconnect (`oc_store_stale()`, cleared by a head read; no new requests, oracle unchanged, 226 cases 0 differ). The app reads the selected session again (info, head, permissions, forms, inbox) on every reconnect, and on select reads a stale session again. test_store: 8 checks (new `reconnect_stale`).
2. oclive's `same()` used `json_equal`, which is 0 for two NULLs: untitled sessions left on the lane server by earlier phases always differed (`checks=7 failed=6` with no storm). Fixed; baseline then `PASS oclive: 7 checks, 0 failed`.
3. A stalled connection releases the session list and the events it held at the same moment, in either order; a check could compare a list against a store that had not yet folded the events. Hence the 1.5 s wait and the skip rule above.
4. AROSTCP refuses new connections past about 54-60 open sockets in all (Dell: 9 tasks x 6 = 54 pass, 10 x 6 = 60 fail; before the cap 1 task x 48 passed, 1 x 64 and 2 x 32 failed with 45 of 320 bad). Errors: `Failed to connect to 192.168.1.81:4196 after 36 ms: Could not connect to server`. The host to the same server: `640 requests, 0 bad` at 128 at once. The QEMU lane showed the same (8 x 32 uncapped: `12800 requests, 9290 bad`), so it is the stack, not SLIRP.
   - Fix: `CURLMOPT_MAX_TOTAL_CONNECTIONS` 6 per oc_net task (`OC_NET_MAX_CONNS`); more requests wait in curl's queue.

## Results

- Host storm, 300 s: `chaos: conns=275 drops=19 outages=4 stalls=10 refused=28 cut=132`, `reconnects=38`, `checks=51 failed=0`, `PASS oclive: 51 checks, 0 failed, stream connected, ws 62/63` (before the skip rule).
- Host storm, 120 s, final rules: `checks=13 failed=0`, `8 checks skipped`, `PASS oclive: 13 checks, 0 failed, stream connected, ws 27/27`.
- QEMU lane storm, 300 s: `events=198 batches=102 merged=0 reconnects=38 overflows=0`, `checks=29 failed=0`, `21 checks skipped`, `ws drops=23 reopens=23 lost=1`, `live-delta=127040`, `PASS oclive: 29 checks, 0 failed, stream connected, ws 62/63`.
- Dell storm, 300 s, over the LAN to a proxy on 192.168.1.81:4197: `reconnects=38`, `checks=29 failed=0`, `22 checks skipped`, `ws drops=23 reopens=23 lost=1`, `live-delta=-262144`, `PASS oclive: 29 checks, 0 failed, stream connected, ws 62/63`; proxy `conns=296 drops=19 outages=4 stalls=10 refused=32 cut=127`.
- ocstress 50 rounds of 8 tasks x 32 requests with the cap:
  - Host: `5120 requests, 0 bad` (20 rounds).
  - QEMU lane: `12800 requests, 0 bad`, round avg 617 ms, `live-delta=-2567216`, after-free above start.
  - Dell: `12800 requests, 0 bad`, round min 160 avg 288 max 476 ms, `live-delta=-2899568`, `after-free=3909648720` above `start=3908566064`.
- `ci/aros-test.sh`: 7/7 on QEMU and the Dell (store 8 checks). Gates: `PASS gates: 26 file(s), r12=0, libpthread absent`.
