# Phase 0 spike log (project measurements)

> Source: this project's own runs (ci/, spikes/, build/vm lane, Dell e6320 lane)
> Collected: 2026-12-02
> Published: 2026-12-02

## Toolchain
- AROS ABI v1, clang 20 driver `--target=x86_64-unknown-aros -mcmodel=large -mno-red-zone`; library base passed as the last C argument (r12 count 0 in hello).
- SDK frozen into build/sdk from core-pc-x86_64.pre-smp-20261202 after another project began clean-rebuilding the shared core-pc-x86_64 tree mid-session.
- Deps cross-built: jansson 2.14.1, OpenSSL 4.0.1 (no-threads no-asm), curl 8.21.0 (websockets, no threaded resolver, no threadsafe).

## Crash before main
- QEMU guest stdc.library 0.49 (09/22/26) lacks `__stdc_set_taskexit`; SDK libpthread's init calls it -> "Illegal address access in strlen" before main.
- Fix: curl built without threading; ocore/src/oc_aros_tls.c supplies pthread_once/key/getspecific/setspecific/mutex/testcancel on exec semaphores, so libpthread is not linked (`__pthread_Init_Func` count 0).

## curl on AROSTCP
- `setsockopt(SO_NOSIGPIPE)` fails with "Protocol not available" -> every connect rc 7 ("connect to  port 0 ... No error"). Fix: USE_SO_NOSIGPIPE disabled for __AROS__.
- Blocking sockets (curlx_nonblock no-op) made CURLOPT_TIMEOUT never fire (SSE ran past 714 s of a 600 s timeout). Contrib's non-blocking IoctlSocket(FIONBIO) path kept; no tcp_output panic seen.

## Results, QEMU (rtl8139, slirp) lane
- info: `PASS info: version=2.4.3 ... (typed decode)`, `PASS auth: wrong password -> status 401`
- ws: `PASS ws: echo seen (47 bytes received)`
- sse 30 s: `curl=28 (Timeout was reached) after 30s frames=1 heartbeats=3 decoded=1 unknown=0 bad=0`
- link: handshake ok, but slirp showed the welcome queued (SendQ 22 -> 19) and the guest received 31 / 1 / 160 byte pieces over ~5 s; welcome sometimes timed out.

## Results, Dell E6320 (real hardware, ABI v1 SMP, e1000, Kickstart 51.51)
- noise: `PASS noise: 0 failure(s)` (cacophony 6 messages, snow 5 messages, transcript 9 outputs)
- info + 401, ws echo, sse 30 s: all PASS (same lines as QEMU)
- link join: `link: welcomed as "dell" (join)`, reconnect: `link: welcomed as "dell" (reconnect)`; message 2 (192 bytes) and welcome (20 bytes) each in one read.

## Noise
- oc_noise.c reproduces snow @ 8ac60f5 vectors and upstream link-v1-transcript.json byte for byte on Linux (ASan/UBSan) and AROS.
- Live: experimental.machine.add (needs OPENCODE_FLAGS=machines) gives an `ocjoin_` string; join and reconnect both welcomed.

## Zune (S0.7)
- Custom Area subclass renders H1/H2, **bold**, `code` spans and bullets with Vera Sans/Mono outline fonts while streaming 5-byte chunks; Software Failure "Privilege violation" in krnBug on reaching the line with accented UTF-8 (codesets conversion suspected). Open.

## Dell 10-minute soak
- `sse: curl=28 (Timeout was reached) after 600s frames=9 heartbeats=41 decoded=9 unknown=0 bad=0 max_frame=463 first=server.connected`

## Dell Zune run
- Job 20261202-164355-3805425-1 (put octranscript 41328 bytes, `Run octranscript 25`, screenshot at 6 s): the e6320 agent took the job at 16:43:55 and never answered; no TCP data from the Dell after that and no ping reply. The Dell needs an owner reboot. The job was removed from the spool so it does not run again.

## Dell Zune retry (after owner reboot, agent session 798)
- `Run >NIL: RAM:oc/b0 ...` (plain C, fopen only) and `Run >NIL: RAM:oc/bo ...` crash before main: Software Failure, function Exec_43_Remove, stack through `__startup_fromwb`. `Run >RAM:oc/echo.out C:Echo hello` works. The same b0/bo/b0m/bgfx/bdf binaries run directly all pass; bo opens muimaster.library v19.82 fine.
- Direct run `octranscript3 10 nocs nofont`: `PASS transcript: 577/577 bytes streamed in 5-byte chunks, 117 draws, codesets=no(-), fonts body=ok mono=ok`
- Direct run `octranscript3 10 nocs` (Vera outline fonts): same PASS line.
- Not run on the Dell yet: codesets.library conversion (the QEMU crash point); a crash in a direct run would wedge the agent.

## S0.7 crash found (QEMU)
- cs/cs2 bisect: CodesetsUTF8ToStr to "ISO-8859-1 + Euro" converted every prefix of the accented line correctly, with and without CSA_MapForeignChars, direct and under Run.
- Cause: in octranscript, a line that was only "- " so far left 0 bytes to convert; to_local() returned an AllocVec buffer and free_local() released it with CodesetsFreeA -> "Privilege violation" in krnBug. Fixed by returning a static empty string that is never freed.
- After the fix: `PASS transcript: 577/577 bytes streamed in 5-byte chunks, 117 draws, codesets=yes(ISO-8859-1 + Euro), fonts body=ok mono=ok`. café, naïve, über, "->" for the arrow and the euro sign render; the emoji falls back to "?". Underscores in the Vera Mono code block do not show, even with 2 px more line height.

## S0.7 on the Dell after the fix (agent session 799, started directly)
- `PASS transcript: 577/577 bytes streamed in 5-byte chunks, 117 draws, codesets=yes(ISO-8859-1 + Euro), fonts body=ok mono=ok`

## Gate G0 inputs (measured 2026-12-02)
- ocgen manifest (ocore/gen/manifest.json): schemas 575, operations 201, streaming_operations 2, c_types 1014, files 4. openapi-2.4.3.json: `V2Event` oneOf has 105 variants, `Session.Event.Durable` 48.
- Generated sources: oc_types.c 21860 lines, oc_types.h 9165, oc_api.c 3099, oc_api.h 1176 (35300 total).
- Size: build/aros/ocprobe (curl + OpenSSL + jansson + generated code) text 5895750, data 107096, bss 17924 bytes (llvm-size); octranscript 43200 bytes.
- Not done in Phase 0: no Docker toolchain container (S0.1 used ci/ scripts with the SDK frozen in build/sdk); no HTTPS run (S0.2 used HTTP to a local server); no 10-minute SSE run on QEMU; QEMU lane still rtl8139, not e1000.
