# Phase 7 Hardening

> Sources: project work log, 2026-12-05; project work log, 2026-12-06; project work log, 2026-12-07; project work log, 2026-12-30
> Raw: [OpenCode moves from AROS Contrib to AROS Ports](../../raw/port/2026-12-07-aros-ports-pull-request.md); [Phase 7 slice 1: large transcripts](../../raw/port/2026-12-05-phase7-large-transcripts.md); [Phase 7 slice 2: the Zune transcript and turn ends](../../raw/port/2026-12-05-phase7-transcript-and-turns.md); [Phase 7 slice 3: reconnect storms and AROSTCP stress](../../raw/port/2026-12-05-phase7-storms-and-stress.md); [Phase 7 slice 4: Mungwall and crash capture](../../raw/port/2026-12-05-phase7-mungwall-and-crash-capture.md); [Phase 7 slice 5: fuzz corpus in CI](../../raw/port/2026-12-05-phase7-fuzz-corpus-in-ci.md); [Phase 7 slice 6: 24 h soak on QEMU and the Dell](../../raw/port/2026-12-06-phase7-soak.md); [oclive: late WebSocket echoes](../../raw/port/2026-12-06-oclive-late-echo.md); [Phase 7 slice 7: docs, installer, screenshots, 1.0.0](../../raw/port/2026-12-07-phase7-docs-installer-v1.md); [Release 1.0.0: GitHub, the contrib pull request and the Dell](../../raw/port/2026-12-07-release-1.0.0-contrib-dell.md); [Dell E6320 deployment and spike server](../../raw/port/2026-12-09-dell-deployment.md); [The live test overflowed its stack](../../raw/port/2026-12-30-live-test-stack-overflow.md); [The live test on the Dell](../../raw/port/2026-12-30-live-test-on-the-dell.md)
> Updated: 2026-12-30

## Overview

Phase 7 makes the client hold up under long use before v1.0: soaks, reconnect storms, large transcripts, AROSTCP stress, Mungwall, crash capture, fuzzing in CI, then documentation and an installer.

## Slices

| Slice | Content | State |
|---|---|---|
| 1 | Large transcripts: store and view at 10000 messages and parts | done 2026-12-05 |
| 2 | The Zune transcript class with a large text; turn-end scan | done 2026-12-05 |
| 3 | Reconnect storms and AROSTCP stress (many connections, server restarts) | done 2026-12-05 |
| 4 | Mungwall run of the AROS tests; crash capture to serial | done 2026-12-05 |
| 5 | Fuzz corpus in CI | done 2026-12-05 |
| 6 | 24 h soak on QEMU and the Dell | done 2026-12-06; 2 WebSocket echoes lost on QEMU |
| 7 | AmigaGuide and HTML docs, Installer script, screenshots; v1.0 | done 2026-12-07; 1.0.0 published and installed on the Dell |

## Slice 1: large transcripts

- `test_big` builds a session from events: 10000 assistant messages, and one message with 10000 text parts, then renders the transcript. It checks that 10x the work takes under 30x the time. It runs on the host, in `make aros` and in `ci/aros-test.sh` (7 programs).
- It found two quadratic paths in the store: every event searched the message list from the start (and every new message scanned it for a duplicate), and every new text part counted all parts of its message.
- Fix: a per-session index from message id to position, kept on appends and rebuilt after other changes; searches from the end; running part counts. The store oracle is unchanged.

| Run | 10000 messages | 10000 parts |
|---|---|---|
| Host, before | 4832 ms | 1664 ms |
| Host, after | 83 ms | 38 ms |
| Dell, before | 79680 ms | 10900 ms |
| Dell, after | 1040 ms | 500 ms |
| QEMU lane, after | 520 ms | 140 ms |

- The view (`oc_view_transcript`) was already linear: 138903 bytes in 20 ms on the Dell.
- Still open after slice 1: the Zune transcript class with a large text, `has_live_tool()` and `tool_part()` (see slice 2).

## Slice 2: turn ends and the Zune transcript

- A third `test_big` case (turns with a tool call each, ending with `session.execution.succeeded`) took 10482 ms for 10000 turns on the host. The cause was `has_live_tool()`, which looks at every part of every message when a turn ends; upstream cli-rs does the same.
- The answer is unchanged, but messages already found without a live tool are skipped until one of them is looked up again for a change (or the transcript is replaced). A test checks that a tool still streaming in an old message keeps asking for a head read, and that a new tool in a scanned message is seen; the previous store passes it too.

| Run | 10000 turns |
|---|---|
| Host, before | 10482 ms |
| Host, after | 132 ms |
| QEMU lane, after | 1080 ms |
| Dell, after | 1660 ms |

- `trbig` drives the real Zune transcript class: first fill, 50 streamed deltas (view + Set + draw each, as the app does), scrolling. On the Dell at 10000 turns (777985 bytes, 80004 lines): first fill 40 ms, an update 44.0 ms (17.6 ms at 1000 turns), scroll 6.7 ms. QEMU: an update 52.4 ms at 10000 turns. Layout is redone only from the first changed line; the whole text is rendered and converted again on each update.
- Still open: `tool_part()` scans one message's parts for a new tool id.

## Slice 3: reconnect storms and AROSTCP stress

- `tests/live/chaos.py` sits between oclive and the server and drops, refuses and stalls connections; `tests/live/storm.sh` runs it with drive.py, and `ci/vm-lane.sh` starts it inside the lane on request (`build/vm/storm.go`). oclive's storm mode reopens the WebSocket and counts a store difference only across two checks on one unbroken stream.
- Found: a session deleted while the stream was down stayed in the store. Upstream invalidates every read on a reconnect and its views read again; ours did not. Now the store marks sessions stale (`oc_store_stale()`, no new requests, oracle unchanged) and the app reads the selected session again on every reconnect and a stale one on select.
- Found: AROSTCP refuses connects past about 54-60 open sockets in all (54 pass, 60 fail on the Dell; the same on the QEMU lane, so not SLIRP). curl now keeps at most 6 connections per network task.
- Harness fixes: `json_equal(NULL, NULL)` is 0 (untitled sessions always differed); a stall releases the list and its held events together, so a check waits 1.5 s and is skipped if events came meanwhile.

| Run (300 s storm) | Reconnects | Checks | Failed | WebSocket |
|---|---|---|---|---|
| QEMU lane | 38 | 29 | 0 | 62/63, 23 reopens |
| Dell | 38 | 29 | 0 | 62/63, 23 reopens |

- ocstress, 50 rounds of 8 tasks x 32 requests: `12800 requests, 0 bad` on the QEMU lane and the Dell (Dell round avg 288 ms); without the cap the lane had 9290 bad.

## Slice 4: Mungwall and crash capture

- Mungwall is switched on with the boot argument `mungwall`; `AvailMem(MEMF_CLEAR)` checks every wall (`tests/aros/mwscan.c`, run after each program). The QEMU lane image does not boot with it (`Could not open intuition.library`); an ISO built from the AROS tree (`build/aros-pc`) does, so the tests ran from that ISO by hand. AROSTCP could not be started there, so the network programs ran without a stack.
- Found: a program that returned with an ocore task still running crashed (`ocore network`, `Illegal address access`): AROS unloads a program's code at exit. oclive left its network task on an early error path. Now every ocore task is stopped at exit by an `atexit` handler (`oc_task_on_exit`: oc_net stops, oc_ws closes, others are joined); `tests/aros/tsexit.c` returns with a request in flight.
- Found: child processes got `NP_Output=Output()`, so the shell's output handle was freed when they ended (`[DoPkt] ... BAD handler port ... (action 87)` flood). They now get their own NIL: streams.
- Crash capture (`ocore/src/oc_aros_crash.c`, `oc_crash_install`): a trap handler on the main task and every ocore task moves the crashed task to a reporting routine, which writes registers and a frame-pointer backtrace named by `debug.library` to serial (`RawPutChar`) and to `T:<name>.crash`, then hands the original crash to the system requester. Installed in OpenCode, ocworker and OCUpdate.

| Run | Result |
|---|---|
| Mungwall ISO, 8 test programs | all PASS, no wall hit |
| Mungwall ISO, tsexit (5 no stack, 3 with stack) | all `rc=0` after both fixes |
| `tcrash main`, ISO serial | `deep_write+0x4`, `main+0x79` ... then `Program failed` at the same PC |
| `tcrash task`, QEMU lane | `T:tcrash.crash` with `deep_write+0x4`, `task_entry+0x3d` |
| `ci/aros-test.sh` | 7/7 on QEMU and the Dell |

- Still open: Mungwall in CI needs a lane image that boots with it; network programs under Mungwall need AROSTCP on the ISO.

## Slice 5: fuzz corpus in CI

- Five new libFuzzer targets for other input from the network or the home: the update feed and version strings (`fuzz_update`), LHA archives (`fuzz_lha`, run inside bwrap because it writes files), patches (`fuzz_diff`), the app's views and forms on server JSON (`fuzz_view`), and the worker's path mapping and base64 (`fuzz_mfs`). WebSocket framing is curl's, so it is not fuzzed here.
- The corpus is committed, minimized (`tests/fuzz/corpus/<target>`, `make fuzz-merge`). `make test` replays it for all ten targets through `tests/fuzz/replay.c` with the host compiler and ASan/UBSan (497 ms). `ci/upstream.sh` runs `make fuzz` (60 s per target by default) after the tests, since a new upstream spec changes the generated decoders.
- Nothing was found: 120 s on all ten targets, then 600 s on the five new ones (for example update 150074202 and mfs 139136049 executions); lha is slow (578033 in 600 s) because every input is a file written and unpacked.

| Target | Corpus inputs |
|---|---|
| event | 1166 |
| decode | 1100 |
| view | 465 |
| store | 447 |
| sse | 196 |
| lha | 182 |
| diff | 140 |
| mfs | 110 |
| update | 78 |
| link | 11 |

## Slice 6: 24 h soak

- Each machine ran the app, `oclive` (PTY WebSocket echo every 5 s) and host `drive.py` load for 86400 s; the Dell also ran `ocrexx` with a prompt every 30 min (48). Programs were started with `ocspawn` (own CLI, output file, PROGDIR:), because the spike agent waits for every command and C:Run on the Dell gives a C program no CLI. AROS keeps a program's output file locked until it exits, so results are read afterwards.
- drive.py: 129396 operations on the Dell and 129330 on QEMU, 0 errors each. The app ended with `PASS desktop` on both; ocrexx `48 sent, 0 failed`, each with the model's reply.
- oclive: 0 failed checks and 0 reconnects on both (Dell 16185 checks, QEMU 16180). Dell `ws 17264/17264`, `PASS oclive`. QEMU `ws 17225/17227`, `FAIL oclive`: lines 13022 and 13023 (about t=65303 s) did not come back within 5 s; the next line did, with no reconnect. Cause not found; oclive then could not tell a late echo from a lost one.
- Since then oclive watches a missed line for 120 s more (`OCLIVE_WS_LATE_MS`): if it comes back it is reported as late and does not fail the run; otherwise it is lost. `make test-live` checks both with `tests/live/ws-slow.sh` (line 3 held 7 s, line 5 dropped); the same check passes on QEMU (`line 3 came back late (7034 ms)`, `line 5 lost`).
- Memory: no leak. QEMU's idle Avail after the runs is above oclive's first sample. On the Dell, first − after-free (39416080 bytes) equals 24 h of the idle system's fall (265312 bytes in 582 s, 39386523 bytes per 86400 s), as at gate G2.

| Machine | drive.py operations | oclive checks | WebSocket lines | Result |
|---|---|---|---|---|
| Dell | 129396, 0 errors | 16185, 0 failed | 17264/17264 | PASS |
| QEMU | 129330, 0 errors | 16180, 0 failed | 17225/17227 | FAIL (2 lost) |

## Slice 7: docs, installer, 1.0.0

- One ASCII source, `docs/OpenCode.md`, becomes `OpenCode.guide` and `OpenCode.html` (`tools/docgen.py`, `make docs`, checked in `make test`). docgen fails on non-ASCII, links to missing nodes and guide lines over 76 columns; `@wordwrap` is not used because it joins code and table lines.
- `tools/mkicons.py` makes PNG icons with the SDK's `ilbmtoicon` for all six icons (OpenCode, OCUpdate, OpenCode.guide, Install-OpenCode, ocworker-autostart, drawer). `tools/make_opencode_icon.py` draws the OpenCode icon alone: a 46x46 terminal screen with `</>` code brackets, `>` prompt and cursor, in the project's INK/PAPER/ACCENT palette. The drawer icon ships as `Icons/drawer.info`, since the updater refuses paths outside the archive's `OpenCode/` root.
- The lane's Installer V43.3 skips `askdir` and copies nothing; the AROS tree's V44.10 works. Both read tooltypes from Installer's own icon, so `Install-OpenCode` is an IconX script that passes `SCRIPT=OpenCode.install`. `OpenCode.install` stops on an Installer older than 44 with a note to copy by hand (seen on the lane with V43.3).
- V44.10 quirks: `select` counts from 1, `askbool` returns 0 while showing "Yes" (so no autostart question), `run` needs full paths, and `copyfiles` asks before replacing unless `( delopts "askuser" )`.
- On QEMU the V44.10 install filled `SYS:Utilities/OpenCode`, MultiView showed the guide, and the installed app connected. Screenshots are in `docs/screenshots/`, cropped to the program's window.
- Lane GUI driving: mouse clicks do not arrive, `sendkey` keys do, but only to the active window.
- 1.0.0: `make test` and both `make aros` builds pass, `ci/release.sh 1.0.0` made and signed both archives (17 files; 8421983 and 8422504 bytes) without publishing, and `aros_arch_gate.py` passes on both. The Dell could not be driven (its agent needs proto>=2).
- Published the same day: `v1.0.0` on GitHub (stable, then beta and dev feeds), with its source archive. The contrib recipe in pull request 97 moved to 1.0.0; its first build failed to link (`U oc_crash_install`) because the recipe lacked `oc_aros_crash`, and it now also installs `OpenCode.guide`. The Dell got the published Dell build in `SYS:Utilities/OpenCode`; `OCUpdate CHECK` there says `OpenCode 1.0.0 is up to date (stable channel)`. The same day the recipe moved to AROS Ports (aros-development-team/ports#28, `network/opencode`; Contrib #97 closed), see [Packaging a Program for AROS Ports](../aros/ports-packaging.md). Single commands to the Dell's agent go through when retried; see [Phase 6 Updater and Release Pipeline](phase6-updater.md).

## Dell deployment (permanent)

OpenCode 1.0.0 is installed on the Dell E6320 (machine "dell5", agent "e6320") at `SYS:Utilities/OpenCode`. The Dell is on the local network at 192.168.1.60 with AROSTCP running. The OpenCode GUI is running and connected to host `opencode serve` at http://192.168.1.81:4096.

**Installed components** (all from the Dell archive `OpenCode-1.0.0-aros-x86_64-dell.lha` on GitHub): OpenCode (10701048), OCUpdate (10176872), ocworker (10217680), cacert.pem (182304), OpenCode.guide (13772), OpenCode.html (15697), icons, ocworker-autostart (2771), Catalogs/german (4492) and Catalogs/dutch (4420), drawer icon `SYS:Utilities/OpenCode.info` (2424 bytes), desktop icon `SYS:OpenCode.info` (2648).

**Update status**: `OCUpdate STATUS`: `installed 1.0.0, target aros-x86_64-dell, channel stable`. `OCUpdate CHECK` over HTTPS: `OpenCode 1.0.0 is up to date (stable channel)` (rc=5).

**Machine worker**: paired as machine "dell5". Identity in `ENVARC:OpenCode/` (machine.key, .home, .url). Home: `RAM:`. Autostart via `S:OpenCode-Run` + `S:OpenCode-Startup` from `S:User-Startup`; the worker waits for AROSTCP, then 10s, then runs `ocworker - -`, retrying every 3s when the link drops. The running worker is the old version in memory; the new one starts at the next Dell reboot.

**OpenCode GUI**: launched via `Run SYS:Utilities/OpenCode/OpenCode "http://192.168.1.81:4096" PASSWORD <password>`. Full-screen OpenCode window visible on screen. `OPENCODE_PASSWORD` set in `ENV:` on the Dell for authentication.

**Network stack**: AROSTCP running on the Dell (Process 7 in `Status`).

**Spike server** (host side, for Dell connections): `python3 build/vm/spike/spike_server.py serve --port 9292 --bulk-port 9192 --spool build/dellvm/spool --pairs build/dellvm/spool/pairs.json`. Running on port 9292 (agent control) / 9192 (bulk transfer). Spool: `build/dellvm/spool/`. Pairs: `{"name":"e6320", ...}`. Password: `build/vm/password`. Dell agent (e6320) connected from 192.168.1.60.

**Needed for permanent operation**:
1. Dell owner reboot (new ocworker starts in memory at boot)
2. Post-reboot verification of autostart and GUI launch

## The live test that hung the Dell (2026-12-30)

`tests/live/test_app.c` hung the Dell twice. Its `main()` had 194856 bytes of arrays on the stack, and a whole run used 206464, more than the 200000 bytes a program gets from the remote agent, on the Dell and in QEMU. The overflow damaged AROS's memory lists. The app itself was not at fault. The same hang came back in 2 of 2 QEMU runs started that way; with the arrays static, 14 runs did not hang, and the test uses 14480 bytes. The fixed test then passed on the Dell against OpenCode 2.6.7: 129 of 129 checks, one run, with a 1048576-byte stack.

What to take from it:
- **Start a test the way the target does.** Earlier QEMU runs passed because their script set a 1048576-byte stack.
- **Large arrays are static** in anything that runs on AROS. A Shell gives 40960 bytes, and an overflow gives no message. `ci/aros-stack.sh` (part of `make test`) now checks the live tests too. It cannot see inside curl or OpenSSL.
- **A silent hang, or an error box without text, can be damaged memory.** AROS finds the damage in `FreeMem` while it holds the memory lock, and then needs memory to show the alert.
- **On the Dell, log to its disk and to the host.** FAT writes stay in memory for a second or more, so each line needs ACTION_FLUSH after the close. Try new programs in QEMU first.

## See Also

- [Phase 2 Core](phase2-core.md)
- [Gate G2 Report](gate-g2-report.md)
- [Risks and Open Questions](risks-and-open-questions.md)
- [Phase 6 Updater and Release Pipeline](phase6-updater.md)
