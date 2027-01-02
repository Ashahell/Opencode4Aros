# Blood on AROS

> Sources: project work log, 2026-12-29; project work log, 2026-12-30; project work log, 2027-01-01
> Raw: [Blood on AROS](../../raw/port/2026-12-29-blood-on-aros.md); [The diff module in Blood](../../raw/port/2026-12-29-blood-diff-spike.md); [Its run on AROS](../../raw/port/2026-12-29-blood-diff-aros-run.md); [Its slow byte loops](../../raw/port/2026-12-29-blood-diff-library-search.md); [The event-stream parser in Blood](../../raw/port/2026-12-29-blood-sse-spike.md); [The fork on 0.0.27](../../raw/port/2026-12-30-blood-fork-0.0.27.md); [The parser inside the app](../../raw/port/2026-12-30-blood-sse-in-the-app.md); [The LASTREPLY limit](../../raw/port/2026-12-31-lastreply-limit.md); [The Blood build of the app](../../raw/port/2027-01-01-blood-build-of-the-app.md); [The Blood build on the Dell](../../raw/port/2027-01-01-blood-app-on-the-dell.md); [Blood calls AROS](../../raw/port/2027-01-01-blood-calls-aros.md); [The unpacker in Blood](../../raw/port/2027-01-01-blood-update-unpacker.md); [API types in Blood](../../raw/port/2027-01-01-blood-api-types-trial.md); [The session store in Blood](../../raw/port/2027-01-01-blood-session-store.md); [The form helpers in Blood](../../raw/port/2027-01-01-blood-form-helpers.md); [The fork on 0.0.30](../../raw/port/2027-01-01-blood-fork-0.0.30.md); [The known failures, fixed](../../raw/port/2027-01-01-blood-fork-known-failures-fixed.md); [The local settings document in Blood](../../raw/port/2027-01-02-blood-local-settings.md); [The pure half of oc_rt in Blood](../../raw/port/2027-01-02-blood-rt-runtime.md); [The store-free view helpers in Blood](../../raw/port/2027-01-02-blood-view-helpers.md); [The remaining pure status helpers in Blood](../../raw/port/2027-01-02-blood-view-status.md); [The pure half of oc_mfs in Blood](../../raw/port/2027-01-02-blood-mfs-pure.md); [oc_ws_url in Blood](../../raw/port/2027-01-02-blood-ws-url.md); [The transcript builder in Blood](../../raw/port/2027-01-02-blood-transcript.md); [The SSE batches and connection policy in Blood](../../raw/port/2027-01-02-blood-sse-batches.md); [The unified-patch rows in Blood](../../raw/port/2027-01-02-blood-diff.md); [The status panel in Blood](../../raw/port/2027-01-02-blood-status-panel.md); [The store-backed rows and pickers in Blood](../../raw/port/2027-01-02-blood-rows-pickers.md); [The tab label in Blood](../../raw/port/2027-01-02-blood-tab-label.md); [The update pure halves in Blood](../../raw/port/2027-01-02-blood-update.md); [The ARexx dispatch decision in Blood](../../raw/port/2027-01-02-blood-rexx.md); [The oc_app request builders in Blood](../../raw/port/2027-01-02-blood-app-requests.md); [The oc_app tab and change classification in Blood](../../raw/port/2027-01-02-blood-app-tabs.md); [The watch_session alert decision in Blood](../../raw/port/2027-01-02-blood-app-watch.md); [The remaining oc_app request decisions in Blood](../../raw/port/2027-01-02-blood-app-requests-2.md); [The oc_mproc and oc_noise pure halves in Blood](../../raw/port/2027-01-02-blood-mproc-noise.md); [The OCUpdate CLI decisions in Blood](../../raw/port/2027-01-02-blood-ocupdate-cli.md); [The oc_app reply handling in Blood](../../raw/port/2027-01-02-blood-app-replies.md); [The oc_why_of decision in Blood](../../raw/port/2027-01-02-blood-why.md); [The oc_update message layout in Blood](../../raw/port/2027-01-02-blood-update-message.md); [The oc_call error decision in Blood](../../raw/port/2027-01-02-blood-oc-call.md); [oc_ws_url wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-ws-wired.md); [The oc_mfs pure functions wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-mfs-wired.md); [oc_mproc_cmdline wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-mproc-wired.md); [The oc_update string decisions wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-update-wired.md); [oc_why_of wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-why-wired.md); [The oc_noise pure helpers wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-noise-wired.md); [The oc_conn policy wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-conn-wired.md); [The oc_conn policy wired into the AROS Blood build, and run on the Dell](../../raw/port/2027-01-02-blood-conn-aros.md); [The oc_app request builders wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-app-urls-wired.md); [The oc_app reply decisions wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-app-replies-wired.md); [The oc_app tab state wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-app-tabs-wired.md); [The watch_session alert decision wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-app-watch-wired.md); [The oc_view JSON-subtree helpers wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-view-helpers-wired.md); [The transcript builder wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-transcript-wired.md); [oc_view_history_push wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-history-wired.md); [OCUpdate's argument parsing wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-update-args-wired.md); [oc_view_anchor_at wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-anchor-wired.md); [oc_local's document operations wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-local-wired.md); [oc_form's rules wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-form-wired.md); [oc_event_merge wired into the BLOOD=1 build](../../raw/port/2027-01-02-blood-event-merge-wired.md); [Blood wiring state after the 2027-01-02 wiring pass](../../raw/port/2027-01-02-blood-wiring-state.md); [Wiring pass 2](../../raw/port/2027-01-02-blood-wiring-2.md); [The store is now Blood](../../raw/port/2027-01-02-blood-store.md); [Pure decision port done](../../raw/port/2027-01-02-blood-pure-decisions-done.md); [Store-backed bv and bx.decide wired](../../raw/port/2027-01-02-blood-bv-bx.md); [oc_mfs file-call decisions wired](../../raw/port/2027-01-02-blood-bm-decisions.md); [oc_mproc POSIX poll/kill decisions wired](../../raw/port/2027-01-02-blood-bp-poll.md); [Blood has no general syscall surface on AROS](../../raw/port/2027-01-02-blood-syscall-surface.md); [AROS runtime file calls landed](../../raw/port/2027-01-02-blood-aros-runtime-files.md); [AROS runtime socket calls landed](../../raw/port/2027-01-02-blood-aros-runtime-sockets.md); [oc_ws pump and send decisions wired](../../raw/port/2027-01-02-blood-ws-decisions.md); [oc_net decisions wired](../../raw/port/2027-01-02-blood-net-decisions.md); [oc_app done() decisions wired](../../raw/port/2027-01-02-blood-app-done-decisions.md); [ocworker decisions wired](../../raw/port/2027-01-02-blood-worker-decisions.md); [Zune GUI decisions wired](../../raw/port/2027-01-02-blood-gui-decisions.md); [Blood build tested on the Dell](../../raw/port/2027-01-02-blood-dell-test.md); [Harness2 guard and string decisions in Blood (bh)](../../raw/port/2027-01-02-blood-bh-h2.md); [Harness2 tree decisions in Blood (bi)](../../raw/port/2027-01-02-blood-bi-h2-tree.md); [Harness2 ledger check in Blood (hl)](../../raw/port/2027-01-02-blood-hl-ledger.md); [Harness2 fnmatch and leak problem in Blood (hc)](../../raw/port/2027-01-02-blood-hc-context.md); [Harness2 unified diff in Blood (hd)](../../raw/port/2027-01-02-blood-hd-diff.md)
> Updated: 2027-01-02

## Overview

Blood is a compiled language in early pre-alpha. On `phase-2` and in every release the app stays in C. On branch `blood` the goal is the opposite: as complete a Blood client as possible, with as little C as possible (owner decision, 2027-01-01). That branch stays separate. A local fork of Blood, now at 0.0.30 (`~/Work/blood-aros`, branch `aros`) gained a 64-bit ABIv1 target, so Blood modules can be linked into the C app, and Blood can call AROS itself. The diff, the event-stream parser and the updater's unpacker are in Blood and match the C ones. On branch `blood`, `make BLOOD=1` and `blood/aros.sh` build the app with these modules. It works in QEMU on both targets; with the first two it also passed a short run on the Dell; the default build and the releases use no Blood. The fork (`313b4d3a3`) is in a private GitHub repository, `Ashahell/blood-aros`, so others cannot build from it yet (2027-01-01).

## Why the app stays in C

> Status: Outdated (2027-01-01) for branch `blood`, where the goal is now a Blood client with minimal C. Still valid for `phase-2` and the releases.

- Upstream Blood has no AROS target and takes no outside pull requests, so any AROS support is ours to maintain.
- Zune, networking, the worker and the updater are built on AROS calls, curl or OpenSSL.
- Blood's updates can break existing code, and its cryptography and TLS are unaudited.
- [The project decided on all C](porting-strategy.md) on 2026-12-02.

## What the fork can do

| Stage | State |
|---|---|
| 1. Compiler target `x86_64-unknown-aros` | done |
| 2. Core runtime: memory, exit, errors, one task | done |
| 3. Files, console, time | not started; about 250 Linux-only places in Blood's library |
| 4. Tasks and networking | not started; needs a design note first |
| 5. AROS libraries called from Blood | files, a plain window and a callback work (spike s18); Zune not tried |

Five test programs pass on ABIv1 in QEMU with 1 GB and with 6 GB of memory, including a C program that calls a Blood static library 500 times and loses 0 bytes. `aros_lint` reports 0 ERR. These five have not run on the Dell; the Blood build of the app has (below).

## Using a Blood module from C

1. Install Blood 0.0.30 (`blood toolchain install 0.0.30`; another version refuses the fork's source). Set `AROS_SDKROOT` to the ABIv1 SDK and run `aros/build.sh` once in the fork.
2. Build with `aros/bin/aros-blood build --staticlib --emit-header prog.h -o libprog.a`.
3. Link the C program with `libprog.a -lblood_aros -lm`.

Limits that matter here:

- **Never let two tasks be inside Blood at once.** Its thread-local variables are ordinary globals. Different tasks one after the other are fine: 30 in turn gave 0 wrong results (spike s17).
- Files, time, processes, signals, threads and networking return "function not implemented".
- A stack overflow is not caught.

Tried so far: `oc_diff.c` (133 lines) and the parser in `oc_sse.c` (244 lines), below. The session store followed on branch `blood`, with its own JSON module in place of jansson.

## Spike s16: the diff module in Blood (2026-12-29)

`spikes/s16-blood-diff/` holds a Blood twin of `app/oc_diff.c`: the caller owns every buffer, text comes back as offset and length, and `glue.c` presents the unchanged `oc_diff.h` interface. The app does not use it.

- **Equal.** `difftest` compares every field of every row and pair: 101287 inputs, 0 differences, on Linux (also under ASan/UBSan) and on AROS. It can fail: with the CR rule removed it reports 16021 differences. `test_diff.c` (24 checks) and `fuzz_diff.c` (140 inputs) pass unmodified.
- **As fast as the C on AROS, or faster** (QEMU, one run): 0.76 to 1.01 times the C's time through the glue.
- **Slower on Linux:** 1.01 to 1.53 times. What is left is mostly the glue, which builds the row list twice; the Blood call alone takes less time than the whole C call.
- **The first version was up to 14.58 times slower on Linux** (0.92 to 1.09 times on AROS), because the module and its glue looked for line ends one byte at a time. Library searches fixed that.
- Numbers too big for an int: undefined in C; Blood keeps the low 32 bits and goes on.
- Not run: the Dell. Inside the app: see the Blood build below.

So speed is no reason against Blood for such a module; its pre-alpha state still is.

## Spike s17: the event-stream parser in Blood (2026-12-29)

`spikes/s17-blood-sse/` holds a Blood twin of the parser in `ocore/src/oc_sse.c`, which reads data straight from the network. The event queue and the reconnect policy stay in C. Only a test build of the app uses it.

- **Equal.** `difftest` compares callbacks and parser state after every chunk: 140988 streams, 0 differences, on Linux (also under ASan/UBSan with leak checks) and on AROS. It can fail: with one rule broken it reports 12807 differences. `test_sse.c` (134 checks) and `fuzz_sse.c` (196 inputs) pass unmodified.
- **Faster than today's C in normal chunks**, on AROS (QEMU, one run): 0.065 to 0.251 times the C's time for events of 192 bytes and 4 KB in chunks of 1400 and 16384 bytes.
- **Slower when bytes arrive singly:** 8.993 and 9.714 times on AROS.
- **The gain is the algorithm, not Blood.** The C goes byte by byte; Blood searches and copies in bulk. A scratch C parser that does the same also matches, and on Linux Blood takes 1.055 to 3.252 times as long as it in those chunks.
- Not run: the 1 MB events on AROS, and the Dell.

**Inside the app (2026-12-30).** `app.sh` links the real app with this parser, for both targets. Without the Blood parts the same link line makes the Makefile's app byte for byte, so the parser is the only difference. In QEMU, on both targets:

- The app with C and with Blood both pass over ARexx with a long streamed reply: same transcript size (21840 bytes, 308 lines), and the first 3796 bytes of the reply are exact. The rest was not compared.
- `oclive`, the stream test program, recovers from a 110 s storm of cut, refused and stalled connections: 7 and 8 reconnects, 0 failed checks.
- It uses 1432 bytes of stack (C: 1216 and 1288) of the network task's 262144.
- The app is 11159520 bytes instead of 10707408 on aros-x86_64.
- The spike's `glue.c` guards the one-task limit (the Blood build below waits instead): a second task's stream fails, which the app answers with a reconnect. With overlaps forced, 121 and 192 of 400 streams were refused and 0 were wrong.
- Not run: the Dell, a run of an hour or more, and speed inside the app.

It stays a test build: users would see no difference, and releases would depend on our own Blood fork.

The case for Blood here is memory safety, not speed. If the C parser ever needs to be faster, bulk search is a small change to the C.

## Spike s18: AROS calls from Blood (2027-01-01)

`spikes/s18-blood-aros-calls/` is a program of 178 lines with no C of our own. Blood's `extern service` calls the ordinary functions in AROS's link libraries (`libdos.a`, `libintuition.a` and others) by name.

- **Works in QEMU on both targets:** a file of 100000 bytes written, read back and deleted; a window with text, typed keys and a close gadget; a Blood function that AROS calls back.
- Copy structures that AROS owns out with `CopyMem` instead of reading through a raw pointer. Measure their offsets with the C compiler.
- So files and windows need no C layer. Blood's own file functions still don't work on AROS.
- Not tried: Zune, menus, scrolling, sockets, a callback on another task, the Dell.

## Spike s19: API types in Blood (2027-01-01)

- **The generated C is not part of the product.** `ocore/gen` is 57508 lines, but only tests use it; the released programs hold 0 of its decoders. What is left to port is the other 14425 lines of C in the app, core and worker.
- `spikes/s19-blood-types/gen.py` writes chosen API types in Blood. They match the C types: 0 differences in 234270 and 15427 decodes on Linux, and 0 on AROS in QEMU on both targets.
- **Generate only the types a module needs:** the whole event type adds 1457476 bytes of code with `--opt z`, against 293178 in C.
- `std.FieldPatch<T>` with `@std.Json(omit_empty)` keeps absent, null and present apart, as the C's `has_` fields do.
- Not supported: types that contain themselves, and unions inside unions such as `Session.Message.Info`.

## The Blood build of the app (branch `blood`, 2027-01-01)

`blood/` holds the three modules as one package. `make BLOOD=1 test` runs the whole Linux suite with them, `make BLOOD=1 blood-locktest` the lock test, `make BLOOD=1 blood-lh5test` the unpacker's comparison, and `blood/aros.sh TARGET` links the AROS app after `make aros`. Plain `make` still builds the C modules. `blood/README.md` says how to add the next module.

- **One lock guards every Blood call**, because the app calls the diff on its main task and the parser on its network task. The second task waits. Never hold the lock during a callback, `malloc` or `realloc`.
- **Linux:** the full suite passes with Blood and without, 105 PASS lines each.
- **AROS (QEMU, both targets):** the app connects, sends a prompt, shows the reply, a file and a side-by-side diff; 1 file and 29 rows with Blood and with C. The lock test passes with never more than 1 task inside Blood, and fails without the lock with 2 inside. No result was wrong even then, so the test shows the overlap, not damage.
- **The Dell** (`aros-x86_64-dell`, one run): the app connects, shows the reply, the file and the 29 diff rows, and the lock test passes: 184862 diffs, 1403 streams, 0 wrong, never more than 1 task inside Blood. The version without the lock was left out.
- Not run: speed inside the app, and a run of an hour or more.

**The updater's unpacker** (`bl.blood`, the `-lh5-` decoder and its CRC-16; headers and file names stay C):

- **Equal:** 50001 good and damaged inputs, 0 differences on Linux. Planted faults are found.
- **On Linux about twice as fast as the C:** 20.0 ms against 40.7 ms for 4259840 bytes, one run. Not measured on AROS.
- **A real update works in QEMU on both targets:** it installed the signed 1.0.4, all 17 files identical to the release, and rolled back.
- Never reserve the size an archive claims: AROS has no overcommit. The glue reserves no more than the file has left.
- Not run: the Dell, and a damaged archive on AROS.

**The session store** (`bt.blood`, with its JSON in `bj.blood`) is ported but not in the app: Blood does not let C keep a Blood object, so it waits until the app logic is in Blood too. `make BLOOD=1 blood-storetest` compares it with the C store.

- **Equal:** 0 differences in 26507, 71634 and 71270 steps on Linux, and in 26507 on AROS in QEMU on both targets. One known exception: a session id over 95 bytes that is not ASCII.
- **Speed on Linux, one run:** 248 ms against 1057 ms in C for the scenarios, but 71 ms against 35 ms for 3000 messages with tool events, probably because the port leaves out the C's shortcuts for speed.
- It found two crashes in the C store, on a permission request and a tool event without an id. Fixed in the source on both branches; release 1.0.4 has them.
- Not run: the Dell, and speed on AROS.

**The form helpers** (`bf.blood`, the whole of `app/oc_form.c`) are ported too, over `bj.blood`, and not in the app yet for the same reason: they work on a `bj.Doc`. `cd blood && blood test` passes (49 tests), including the `bf` tests, which use the same form and expected error strings as `tests/unit/test_view.c`. `bj.blood` gained `num_of`, `real`, `equal` and the `is_*` checks. Not run on AROS.

**The local settings document** (`bo.blood`, the document operations of `ocore/src/oc_local.c`) is ported too, over `bj.blood`: load normalization, server add/replace/remove, picks, and the POSIX path rule. The file load/save stays in C. Its tests mirror `tests/net/test_core.c`'s `oc_local` scenario; `cd blood && blood test` passes (53 tests). Not run on AROS.

**The protocol runtime's pure half** (`br.blood`, from `ocore/src/oc_rt.c`) is ported too: percent-escaped path/query building as plain `str`, and scalar decoders/encoders over `bj.blood` with the JS safe-integer rule. The arena and `oc_call` stay in C. Its tests mirror `tests/unit/test_rt.c`; `cd blood && blood test` passes (56 tests). Not run on AROS.

**The store-free view helpers** (`bv.blood`, from `app/oc_view.c`) are ported too: count formatting, text/``` block rendering, tool summaries, session/used choices, history, and location path handling. The store-backed rows and pickers stay in C. Its tests mirror `tests/unit/test_view.c`; `cd blood && blood test` passes (61 tests). Not run on AROS.

**The remaining pure status helpers** (`bv.blood`, also from `app/oc_view.c`) are ported too: status, permission, pending, and last-reply rendering/extraction. The transcript builder stays in C. Its tests mirror `tests/unit/test_view.c`; `cd blood && blood test` passes (64 tests). Not run on AROS.

**The pure half of the file worker** (`bm.blood`, from `ocore/src/oc_mfs.c`) is ported too: path normalization, POSIX <-> native mapping, `join`/`base_name`, and base64 via `std.enc`. The file calls stay in C. Its tests mirror `tests/unit/test_mfs.c`; `cd blood && blood test` passes (69 tests). Not run on AROS.

**The websocket URL builder** (`bw.blood`, `oc_ws_url` from `ocore/src/oc_ws.c`) is ported too: scheme mapping, path joining, and query-pair replace/drop/append with `br` percent-escaping. The socket code stays in C. Its tests mirror `tests/net/test_ws.c`; `cd blood && blood test` passes (71 tests). Not run on AROS.

**The transcript builder** (`bv.blood`, `oc_view_transcript` from `app/oc_view.c`) is ported too: message rendering, tool cards with toggles, reasoning folding, and line anchors. The store-backed rows and pickers stay in C. Its tests mirror `tests/unit/test_view.c`; `cd blood && blood test` passes (72 tests). Not run on AROS.

**The SSE batches and connection policy** (`be.blood`, from `ocore/src/oc_sse.c`) are ported too: delta merging over `bj.Doc`, the bounded batch queue, and the reconnect policy on a fake clock. The byte parser stays in `bs`, the network task in C. Their tests mirror `tests/unit/test_sse.c`; `cd blood && blood test` passes (74 tests). Not run on AROS.

**The unified-patch rows** (`bd.blood`, from `app/oc_diff.c`) are ported too: hunk headers, numbered rows, CR stripping, and side-by-side pairing. The drawing stays in C. Their tests mirror `tests/unit/test_diff.c`; `cd blood && blood test` passes (69 tests). Not run on AROS.

**The status panel** (`bv.blood`, from `app/oc_view.c`) is ported too: MCP servers, providers, plugins, VCS files and summary, usage, integrations, and worktrees. The store-backed rows and pickers stay in C. Its tests mirror `tests/unit/test_view.c`; `cd blood && blood test` passes (70 tests). Not run on AROS.

**The store-backed rows and pickers** (`bv.blood`, from `app/oc_view.c`) are ported too, over `bt.Store`: session rows, agents, models, projects, locations, commands, and command parsing. The drawing and app logic stay in C. Their tests mirror `tests/unit/test_view.c`; `cd blood && blood test` passes (73 tests). Not run on AROS.

**The tab label** (`bv.blood`, `oc_view_tab_label`) is ported too, over `bt.Store`: permission/pending-form and running marks, untitled fallback, and a character-boundary cut. Its test feeds the same events the C logic reads. `cd blood && blood test` passes (74 tests). Not run on AROS.

**The update pure halves** (`bu.blood`, from `ocore/src/oc_update.c`) are ported too: settings, feed URL, feed parse, version comparison, host range, path safety, and CRC/little-endian reads. File I/O, downloads, and verification stay in C. Their tests mirror `tests/unit/test_update.c`; `cd blood && blood test` passes (78 tests). Not run on AROS.

**The ARexx dispatch decision** (`bx.blood`, from `app/oc_rexx.c`) is ported too: command table, result-size check, and the per-command decision over `bt.Store`. Executing the action stays in C. Its test feeds the same events the C logic reads; `cd blood && blood test` passes (79 tests). Not run on AROS.

**The oc_app request builders** (`by.blood`, from `app/oc_app.c`) are ported too: session paths, model refs, create/prompt/revert bodies, file URLs, and the diff and info query URLs. Enqueue and the network task stay in C. `cd blood && blood test` passes (82 tests). Not run on AROS.

**The oc_app tab and change classification** (`bz.blood`, from `app/oc_app.c`) are ported too: tab list with 8-tab eviction, next-tab choice, close-tab selection, pending-form count, connection word, and `on_change` bit classification. The store, alerts and pump stay in C. `cd blood && blood test` passes (84 tests). Not run on AROS.

**The watch alert decision** (`bz.blood`, `watch`) is ported too: run-ended, new-permission and new-question alerts with the fresh/quiet suppression and the remembered triple. Alert recording stays in C. `cd blood && blood test` passes (85 tests). Not run on AROS.

**The remaining oc_app request decisions** (`by.blood`) are ported too: permit decision/URL/body, relist, MCP, list-dir and read-file URLs, agent body, and last turn. Enqueue stays in C. `cd blood && blood test` passes (86 tests). Not run on AROS.

**The oc_mproc and oc_noise pure halves** (`bp.blood`, `bq.blood`) are ported too: Shell command-line quoting, output-run slicing, signal names, exit code; nonce layout, proof message, constant-time compare, machine-name rule, rekey cadence. Process control and the crypto stay in C. `cd blood && blood test` passes (90 tests). Not run on AROS.

**The OCUpdate CLI decisions** (`ba.blood`, from `app/ocupdate.c`) are ported too: argument parsing, command validity, start command, host-range wording. Network and update work stay in C. `cd blood && blood test` passes (92 tests). Not run on AROS.

**The oc_app reply handling** (`bb.blood`, from `app/oc_app.c`) is ported too: kind names, ok test, `reply_error` formatting, and the DEFMODEL/SERVER/INFO/PROJECTS body extractions. The `done()` state updates stay in C. `cd blood && blood test` passes (95 tests). Not run on AROS.

**The connection-failure decision** (`bc.blood`, `oc_why_of` from `ocore/src/ocore.c`) is ported too: bad base URL, password, 5xx, no-stack text, curl codes. The core, net task and pump stay in C. `cd blood && blood test` passes (96 tests). Not run on AROS.

**The oc_update message layout** (`bu.blood`, `join_path`, `cafile`, `message`) is ported too: the signed k=v layout with the CR/LF refusal. The digest and verification stay in C. `cd blood && blood test` passes (97 tests). Not run on AROS.

**The oc_call error decision** (`br.blood`, `call_error`) is ported too: non-2xx becomes `ERR_STATUS` or `ERR_DECLARED` with the `_tag` and `message`. The transport send stays in C. `cd blood && blood test` passes (98 tests). Not run on AROS.

**`oc_ws_url` is wired into the app build** (`bw.blood` + `glue_ws.c`, `oc_ws_url` left out of `oc_ws.c` under `OC_BLOOD`) and `bd.blood` now parses bytes directly so FFI offsets stay exact on invalid UTF-8. `cd blood && blood test` passes (100 tests); `make BLOOD=1 test` and `make test` pass. Not run on AROS.

**The `oc_mfs` pure functions are wired too** (`bm.blood` + `glue_mfs.c`: `oc_mfs_native`, `oc_mfs_posix`, `oc_b64_encode`, `oc_b64_decode` left out of `oc_mfs.c` under `OC_BLOOD`). File calls stay in C. `make BLOOD=1 test` and `make test` pass. Not run on AROS.

**`oc_mproc_cmdline` is wired too** (`bp.blood` + `glue_mproc.c`, left out of `oc_mproc.c` under `OC_BLOOD`). Process control stays in C. `make BLOOD=1 test` and `make test` pass. Not run on AROS.

**The `oc_update` string decisions are wired too** (`bu.blood` + `glue_update.c`: `oc_update_cfg_set`, `oc_update_feed_url`, `oc_version_cmp`, `oc_update_host_check` left out of `oc_update.c` under `OC_BLOOD`, over byte cores). Feed parsing, downloads and verification stay in C. `make BLOOD=1 test` and `make test` pass. Not run on AROS.

**`oc_why_of` is wired too** (`bc.blood` + `glue_why.c`, left out of `ocore.c` under `OC_BLOOD`). Wiring fixed `CURLE_URL_MALFORMAT` 1 -> 3. `make BLOOD=1 test` and `make test` pass. Not run on AROS.

**The `oc_noise` pure helpers are wired too** (`bq.blood` + `glue_noise.c`: `nonce96`, `proof_msg`, `ct_eq`, `valid_name` left out of `oc_noise.c` under `OC_BLOOD`). Handshake and crypto stay in C. `make BLOOD=1 test` and `make test` pass. Not run on AROS.

**The `oc_conn` policy is wired too** (`be.blood` + `glue_conn.c`: the seven `oc_conn_*` functions left out of `oc_sse.c` under `OC_BLOOD`, over the struct's bytes). Batch/merge stays in `bj.Doc`; the network task stays in C. `make BLOOD=1 test` and `make test` pass. `blood/aros.sh aros-x86_64-dell` wires it into the AROS build too, and `locktest` and Blood `oclive` pass on the Dell.

## Lessons

- **Check that a comparison really prints what it claims to compare.** The store's reference emptied its request list before printing, so three faults in the port were not seen until the code was read. Undo each fix afterwards to see whether a test notices.

- Don't run two full test suites at once: `h2vm_test.sh` counts folders in `/tmp` and fails in both.
- **A passing Linux suite says nothing about code that only AROS compiles.** The lock's AROS half had a wrong start value and hung every program at its first Blood call; Linux uses a pthread mutex there. Run such a part in a VM before calling it done.

- ARexx `LASTREPLY` returned only about the first 4 KB of a reply (3796 bytes here), in the C app too: its result buffer was 4096 bytes. Don't use it to compare long replies. Fixed in the source 2026-12-31: LASTREPLY returns the whole reply, up to 65535 bytes, and fails with 10 above that ([Phase 4 Desktop Parity](phase4-parity.md)).
- Before crediting Blood with a speed-up, give the C the same algorithm and time that too.
- Search `std.sig` before writing a loop: `std.bytes.find_byte` and `find_byte2` find a byte, `std.slice.copy_bytes` copies a run.
- Never pass `--gc-sections` when linking for AROS: it removes the startup code.
- Linux errno numbers, structures and flags are not AROS's. A runtime written for Linux has to translate them or refuse the call.
- The current loader copes with 32-bit relocations: since upstream 36a4cb4613 (2026-07-23) it keeps a module's sections in one block and retries below 2 GB. The fork's note said otherwise until it was corrected on 2026-12-29.
- **The build host's clang 23.1.5 has a known fault**, according to a warning in Blood: wrong code from loop vectorization at `-O2`/`-O3`, fixed in 23.1.8. This concerns Linux builds; the AROS SDK has clang 20.1.0.
- Blood's own tests can exhaust the machine: one uncapped run reached 20 GB. Run about 100 at a time under an 8 GB limit.

## Tests of the fork

On 0.0.30 (2026-12-31): generated code for 7 other targets equals stock 0.0.30, and `aros/check.sh` passes. The three compiler-test failures first seen here were tests leaking the host environment (a real `/usr/bin/clang` resolving in `host_tool`, the Clang 23.1 warning line in `pgo_report` stderr), not code faults; all fixed on 2027-01-01, with the batches green (546 and 1096 tests). Not run: the QEMU VM run, the Dell, and the spikes.

On 0.0.27 (2026-12-30): generated code for 7 other targets equals stock 0.0.27, and 5,603 of 5,604 compiler tests pass; the other one fails the same way on stock 0.0.27, because of the clang warning above. Both spikes still equal the C on AROS, and s16's timings there did not change.

On 0.0.26 (2026-12-29): generated code for 7 other targets is unchanged. The 493 tests closest to the change pass, and 4,295 of the other 4,296. The one failure also happens on untouched 0.0.26; it comes from the clang warning above. On Arch, set `BLOOD_LIBLLVM=/usr/lib/libLLVM.so.23.1` for test runs, or 25 more fail. Don't leave it set: it also switches normal builds to libLLVM, and whether that has the same fault was not checked.

## See Also

- [Porting strategy](porting-strategy.md)
- [All-C client design](c-client-design.md)
- [Risks and open questions](risks-and-open-questions.md)

**The `oc_app` request builders are wired too** (`by.blood` + `glue_app.c`: `session_path`, `file_url`, `model_ref` and the diff/info/mcp/list/read/permit/relist URL builders left out of `oc_app.c` under `OC_BLOOD`). The JSON body builders stay in C until the app logic is in Blood. `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**The `oc_app` reply decisions are wired too** (`bb.blood` + `glue_app.c`: `app_reply_ok`, `app_kind_name`, `app_reply_error`, `app_def_model`, `app_server_version`, `app_info_data`, `app_projects_entry` used by `done()` under `OC_BLOOD`). `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**The `oc_app` tab state is wired too** (`bz.blood` + `glue_app.c`: tab index/open/next/close, connection word, change classification and pending-form count under `OC_BLOOD`). The watch alert decision stays in C until `bv` is glueable. `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**The `watch_session` alert decision is wired too** (`bz_watch` + `app_watch` in `glue_app.c`, used by `watch_session` under `OC_BLOOD`; permission text from `bv.permission` inside Blood). `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**The `oc_view` JSON-subtree helpers are wired too** (`bv.blood` + `glue_view.c`: count, status, permission, pending, last reply, tool, choices, location resolve, status-panel lists, vcs, usage and integration lookups under `OC_BLOOD`). Store-backed rows/pickers/tab label and the transcript stay in C. `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**The transcript builder is wired too** (`bv_transcript` + `glue_view.c`: `oc_view_transcript` and `oc_view_transcript_tools` under `OC_BLOOD`, anchors appended as `[first, end, id]`). `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**`oc_view_history_push` is wired too** (`bv_history_push` + `glue_view.c`: the settings doc round-trips through Blood under `OC_BLOOD`). `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**OCUpdate's argument parsing is wired too** (`ba_parse_args` + `oc_update_parse_args` in `glue_update.c`: `main` under `OC_BLOOD` parses through Blood and applies settings through the Blood `oc_update_cfg_set`). `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**`oc_view_anchor_at` is wired too** (`bv_anchor_at` + `glue_view.c`). `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**`oc_local`'s document operations are wired too** (`bo_set_server`/`bo_set_pick`/`bo_remove_server`/`bo_pick` + `glue_local.c`). File load/save and `oc_local_server` stay in C. `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**`oc_form`'s rules are wired too** (`bf_*` + `glue_form.c`). `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

**`oc_event_merge` is wired too** (`be_merge` + `glue_sse.c`). The batch queue stays in C. `make BLOOD=1 test` and `make test` pass, and `blood/aros.sh aros-x86_64-dell` passes.

## Wiring pass 2, 2027-01-02

The remaining pure halves are now wired too: `bp` signal/output/exit decisions, `bu` feed parse/message/cafile/safe_rel/crc16/le16/le32, `br.call_error` in `oc_call` (new `glue_rt.c`), the `by` JSON body builders, and the `be` batch queue as serialized JSON state (`oc_evq.blood_state`, stats cached in the struct). See `raw/port/2027-01-02-blood-wiring-2.md`. Verification: `blood test` 123 pass, `make BLOOD=1 test` and `make test` pass, `blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0 ERR). Nothing was run on the Dell in this pass.

## Wiring state, 2027-01-02

Everything pure and JSON-subtree-shaped is now wired into the `BLOOD=1` build (the `oc_view` helpers, transcript, history, anchor, OCUpdate args, `oc_local` document operations, `oc_form` rules, `oc_event_merge`). What is left is stateful: the session store (`bt.Store`) with its request queue and revision tracking, the store-backed rows/pickers/tab label, and the ARexx decision. The Blood FFI is stateless per call, so these need a Blood-side persistent store snapshot.

Findings from the pass: this system's jansson returns NULL from `json_dumps` for a bare string and from `json_loadb` for a bare scalar, so the glue escapes/loads those by hand; `bf_check` encodes failure as `-len` with the error text; `be_merge` returns the JSON length on a sizing call and 1 on the filling call. Verification: `blood test` 120 pass, `blood check` clean, `make BLOOD=1 test` and `make test` pass, `blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0 ERR). Nothing was run on the Dell in this pass.

## The store is wired, 2027-01-02

`ocore/src/oc_store.c` is empty under `-DOC_BLOOD`; `blood/glue_store.c`
presents the whole `oc_store.h` interface over `bt.Store` snapshots,
following the Evq serialized-state pattern: C holds one snapshot byte
string, each call restores it in Blood, operates, and writes the new
snapshot back, size-first, under `ocb_enter`/`ocb_leave` with trap
checks. The snapshot is a `bj.Doc` node-graph export (one record per
node, kids as table indices) plus the queue, change log and session
fields, so values shared between places stay shared after a restore;
the hot delta run is dropped on every round trip. The `bt_*` exports
cover `bt_new`, `bt_apply`, `bt_complete` (request as JSON),
`bt_take_request` (packed `(state_len<<32)|req_len`, -1 when none), the
`bt_sync_*` family, JSON and scalar readers, `bt_revision`,
`bt_changes_since`, `bt_req_line`, `bt_req_url`, and
`bt_catalog_name`. See `raw/port/2027-01-02-blood-store.md`.

Findings from the fuzz corpus: reader results are cached by (export,
argument) and flushed only at the next mutation, so the same reader
call returns the same `json_t` (needed because `json_object_foreach`
re-reads its argument each step; a fresh parse per call crashed
`fuzz_store` on a 200-char session id). `oc_store_family` stays
uncached, returning a new array per call as in C. This jansson build
rejects bare top-level values, so `json_loadb` returns NULL for
`"null"`; the glue synthesizes `json_null()` for that exact text —
that was the whole 116-fold-diff, a catalog answered with `data: null`
reading back as absent instead of a JSON null. Request query keys are
interned in the glue so a returned request's `qk` pointers outlive the
parsed JSON, as the C's literals do. Verification: `blood test` 126
pass, `make BLOOD=1 blood-storetest` 26507 steps 0 differ, `make
BLOOD=1 test` and `make test` pass (including `fuzz-replay`: store 447
inputs), `blood/aros.sh aros-x86_64-dell` passes (7 programs,
`aros_lint` 0 ERR; `glue_store.o` is in the AROS link line and
`libocore.a`'s `oc_store.o` is never pulled). Nothing was run on the
Dell in this pass.

## Store-backed bv and bx.decide wired, 2027-01-02

`app/oc_view.c`'s store-backed functions (rows, rows_at, agents,
models, projects, commands, locations, project_dir, parse_command,
tab_label) are empty under `-DOC_BLOOD`; `blood/glue_view.c` provides
them over `bv_store_*` exports that restore a `bt.Store` from the
snapshot bytes `glue_store` holds, via a read-only `ocb_store_state`
accessor. `oc_rexx_run`'s decision is `bx.decide` over the same
snapshot in `blood/glue_rexx.c`; the action (submit, new session,
abort, select) stays in C. The C's capped-call return is the total,
not the filled count. See `raw/port/2027-01-02-blood-bv-bx.md`.
Verification: `blood test` 128 pass, `make BLOOD=1 test` and `make
test` pass, `blood/aros.sh aros-x86_64-dell` passes (7 programs,
`aros_lint` 0 ERR). Nothing was run on the Dell in this pass. Next:
`app/oc_app.c` main loop/pump, `oc_net.c` transport, `oc_ws.c` socket
part, `oc_mproc.c`/`oc_mfs.c` process/file calls, `worker/ocworker.c`,
and the Zune GUI.

## oc_mfs file-call decisions wired, 2027-01-02

`oc_mfs_call`'s dispatch, stat kind, info object, read-range
clamping, errno kind, move target, parent folder, join and
base_name are decided in `blood/bm.blood` (`bm_plan`, `bm_kind`,
`bm_info`, `bm_read_range`, ...); syscalls and reply building stay
in C. Dual `mfs_*` helpers with identical signatures keep one shared
body for `do_read`/`do_list`/`mkparent`. The AROS build now links
`glue_mfs.o` and the `-DOC_BLOOD` `oc_mfs.o`. See
`raw/port/2027-01-02-blood-bm-decisions.md`. Verification: `blood
test` 132 pass, `make BLOOD=1 test` and `make test` pass,
`blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Next: `oc_mproc`
process-control decisions, `oc_ws` socket part, `oc_net` transport,
`app/oc_app.c` pump, `worker/ocworker.c`, and the Zune GUI — all
syscall/transport-bound, so the AROS runtime in `~/Work/blood-aros`
(open/stat/poll/socket are ENOSYS stubs there) is the blocker.

## oc_mproc POSIX poll/kill decisions wired, 2027-01-02

The POSIX `oc_mproc_poll` state step and the `oc_mproc_kill`
signal-name parse are decided in `blood/bp.blood` (`poll_step`,
`kill_signal`); the AROS runner path is untouched. See
`raw/port/2027-01-02-blood-bp-poll.md`. Verification: `blood test`
133 pass, `make BLOOD=1 test` and `make test` pass,
`blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Next: `oc_ws`/`oc_net`
frame and request decisions, `app/oc_app.c` pump, `worker/ocworker.c`,
and the Zune GUI — all transport-bound, blocked on the AROS runtime
in `~/Work/blood-aros`.

## Blood has no general syscall surface on AROS, 2027-01-02

Assessed in `~/Work/blood-aros`: the runtime gives Blood only
`read`/`write`/`close`/`dup2` on C-opened descriptors, emulated
`mmap` over malloc regions, and single-task pthread shims;
`open`/`stat`/`poll`/`socket`/`fork`/`pthread_create`/time are
ENOSYS stubs in `aros/rt/unsupported.c` (fail-closed). `std.sys`
has no AROS `struct stat` layout either, so runtime shims and
`std.sys` must grow together. Consequences: Blood stays capped at
pure decisions (the `bm`/`bp`/`bw` split is structural), no
concurrency in Blood on AROS, runtime work is build-verifiable
only here, and even a full syscall surface would leave libcurl,
OpenSSL and the AROS GUI as C-library boundaries. Next:
`open`/`stat`/`fstat` plus an AROS layout in `~/Work/blood-aros`,
design note first. See `raw/port/2027-01-02-blood-syscall-surface.md`
and `.handoff/2027-01-02-blood-runtime-fs.md`.

## AROS runtime file calls landed, 2027-01-02

`~/Work/blood-aros` (`460db8436`) now serves the file calls over
posixc — `open`/`stat`/`fstat`/`lstat`/`fstatat`/`mkdir`/`unlink`/
`rename`/`lseek`/`pread`/`fcntl`/`chdir`/`getcwd`/`fsync`/
`ftruncate`/`readlink`/`link`/`fchmod` and friends — translating
Linux flags and repacking `struct stat` into Linux x86-64 words, so
`std.sys` needs no AROS branch. `pwrite` and the `*at` variants posixc
does not serve stay `ENOSYS`; `O_NOFOLLOW` is refused. Verified
build-only there (`aros/build-rt.sh`, `aros/tests/build.sh`, 6
programs, `aros_lint` 0 ERR) and here (`blood test` 133,
`blood/aros.sh aros-x86_64-dell` PASS against the new runtime).
See `raw/port/2027-01-02-blood-aros-runtime-files.md`. Next:
`oc_ws`/`oc_net` frame and request decisions, then the pump, the
worker and the Zune GUI — still blocked on socket/poll support in
the runtime.

## AROS runtime socket calls landed, 2027-01-02

`~/Work/blood-aros` (`b5eb7e3b4`) now serves the socket calls over
bsdsocket.library — `socket`/`connect`/`bind`/`listen`/`accept`/
`send`/`recv`/`shutdown`/`setsockopt`/`getsockopt`/`getsockname`/
`getpeername`/`poll` — translating Linux-shaped addresses and
`poll` to `WaitSelect`. Verified build-only there (`aros/build-rt.sh`,
`aros/tests/build.sh`, 7 programs, `aros_lint` 0 ERR) and here
(`blood/aros.sh aros-x86_64-dell` PASS against the new runtime).
See `raw/port/2027-01-02-blood-aros-runtime-sockets.md`. Next:
`oc_ws`/`oc_net` frame and request decisions in Blood; the
curl-driven pumps stay C, live-net tests only.

## oc_ws pump and send decisions wired, 2027-01-02

The pump's buffer growth, frame handling and `send_all` retry
decision are decided in `blood/bw.blood` and wired through
`glue_ws.c` under `OC_BLOOD`; curl calls and buffers stay in C.
See `raw/port/2027-01-02-blood-ws-decisions.md`. Verification:
`blood test` 136 pass, `make BLOOD=1 test` and `make test` pass,
`blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Next: `oc_net`
decisions, then the `app/oc_app.c` pump, `worker/ocworker.c`, and
the Zune GUI.

## oc_net decisions wired, 2027-01-02

The finished-job error mapping, the pairing error choice and the
stream flush accounting are decided in the new `blood/bn.blood`
and wired through `glue_net.c` under `OC_BLOOD`; the curl
transport stays in C. See
`raw/port/2027-01-02-blood-net-decisions.md`. Verification:
`blood test` 139 pass, `make BLOOD=1 test` and `make test` pass,
`blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Next: the
`app/oc_app.c` pump, `worker/ocworker.c`, and the Zune GUI.

## oc_app done() decisions wired, 2027-01-02

`done_quiet` and `done_gen` are decided in `blood/by.blood` and
wired through `glue_app.c` under `OC_BLOOD`; reply handling and
state updates stay in C. See
`raw/port/2027-01-02-blood-app-done-decisions.md`. Verification:
`blood test` 140 pass, `make BLOOD=1 test` and `make test` pass,
`blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Next:
`worker/ocworker.c` decisions, then the Zune GUI.

## ocworker decisions wired, 2027-01-02

The worker's base64url padding, receive wait/frame steps, message
dispatch and process exit/busy rules are decided in the new
`blood/bk.blood` and wired through `glue_worker.c` under
`OC_BLOOD`; transport and processes stay in C. See
`raw/port/2027-01-02-blood-worker-decisions.md`. Verification:
`blood test` 144 pass, `make BLOOD=1 test` and `make test` pass,
`blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Next: the Zune GUI
(`app/aros/*`).

## Zune GUI decisions wired, 2027-01-02

The UTF-8 tail trim, transcript block/wrap rules, diff cell rule
and @word rule are decided in the new `blood/bg.blood` and wired
through `glue_gui.c` under `OC_BLOOD`; MUI drawing, fonts and
codesets stay in C. See
`raw/port/2027-01-02-blood-gui-decisions.md`. Verification:
`blood test` 147 pass, `make BLOOD=1 test` and `make test` pass,
`blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Remaining C: the
GUI's MUI event/pump code, the `h2/*` harness, and the
AROS-specific TLS/crash glue.

## Pure decision port done, 2027-01-02

Every pure decision half of the shipped code is now in Blood
(bt/bj store, bv view, bx rexx, bm mfs, bp mproc, bw ws, bn
net, by app done(), bk worker, bg GUI), each wired through a
`glue_*.c` under `OC_BLOOD` with C fallbacks kept. Verified at
`7496c85`: `blood test` 147 pass, `make BLOOD=1 test` and
`make test` pass, `blood/aros.sh aros-x86_64-dell` passes (7
programs, `aros_lint` 0 ERR). Nothing was run on the Dell in
this pass. Findings: a -1 field must be packed as `bg + 1`
(`-1 | anything == -1`); packed negative actions decode via
`int16_t`; `cs_trim` keeps a complete multi-byte tail; the
gate's `Design: none (...)` waiver must be one line ending in
`)`; GUI source changes need a fresh `make aros-dell` before
`blood/aros.sh`. Remaining C is OS-bound: `oc_sys.c`, AROS
TLS/crash glue, curl transport, OpenSSL Noise, MUI event/pump
code; the host-only `h2/*` harness still has pure halves.
See `raw/port/2027-01-02-blood-pure-decisions-done.md`.

## Blood build tested on the Dell, 2027-01-02

The Dell was available (agent e6320 responsive). `locktest`
passed on the Dell: 213228 diff calls and 1443 SSE calls, 0
wrong, 0 failed, highest inside 1. Blood `OpenCode` launched
and stayed in its GUI event loop (no crash). The launch exec
blocks the spike agent until the 900s exec timeout, so
follow-up jobs queue behind it. Not tested: server
connection, worker, runtime file/socket calls. See
`raw/port/2027-01-02-blood-dell-test.md`.

## Harness2 guard and string decisions in Blood (bh), 2027-01-02

The host-only `h2/*` harness now has its pure halves in
Blood too: new `blood/bh.blood` (`rel_safe`, `strip`,
`tidy`, `format`, `thousands`, `cleanup`) via
`blood/glue_h2.c`, C originals guarded `#ifndef OC_BLOOD`
in `h2/h2_guard.c` / `h2/h2_util.c`. AROS h2 builds keep
the C originals. Verified: `blood test` 153 pass,
`make BLOOD=1 test` and `make test` rc 0,
`blood/aros.sh aros-x86_64-dell` PASS. See
`raw/port/2027-01-02-blood-bh-h2.md`.

## Harness2 tree decisions in Blood (bi), 2027-01-02

The pure halves of `h2/h2_tree.c` are now in Blood: new
`blood/bi.blood` (`chars`, `normalize`, `allowed`,
`frontmatter`) via `blood/glue_tree.c`, C originals guarded
`#ifndef OC_BLOOD`. `fm_value` / `fm_has` / `fm_word` stay
in C for autotrigger/validate; JSON census, file walking
and validation stay in C. Verified: `blood test` 157 pass,
`make BLOOD=1 test` and `make test` rc 0,
`blood/aros.sh aros-x86_64-dell` PASS; golden `h2_tree`
56 and `h2_oc` 42 checks pass under Blood. See
`raw/port/2027-01-02-blood-bi-h2-tree.md`.

## Harness2 ledger check in Blood (hl), 2027-01-02

`h2_ledger_check` is now in Blood: new `blood/hl.blood`
(pass/fail, sorted duplicate-label set, message text) via
`blood/glue_ledger.c`, C original guarded `#ifndef
OC_BLOOD` in `h2/h2_ledger.c`. Sums, `round6` rounding and
`h2_ledger_dict` stay in C. Verified: `blood test` 159
pass, `make BLOOD=1 test` and `make test` rc 0,
`blood/aros.sh aros-x86_64-dell` PASS. See
`raw/port/2027-01-02-blood-hl-ledger.md`.

## Harness2 fnmatch and leak problem in Blood (hc), 2027-01-02

`h2_fnmatch` and `h2_leak_problem` are now in Blood: new
`blood/hc.blood` via `blood/glue_context.c`, C originals
guarded `#ifndef OC_BLOOD` in `h2/h2_context.c`. The JSON
tree building stays in C. Verified: `blood test` 161 pass,
`make BLOOD=1 test` and `make test` rc 0,
`blood/aros.sh aros-x86_64-dell` PASS. See
`raw/port/2027-01-02-blood-hc-context.md`.

## Harness2 unified diff in Blood (hd), 2027-01-02

`h2_unified_diff` is now in Blood: new `blood/hd.blood`
(splitlines, b2j + autojunk, longest, grouped unified
output) via `blood/glue_hdiff.c`, all of `h2/h2_diff.c`
guarded `#ifndef OC_BLOOD`. Verified: `blood test` 163
pass, `make BLOOD=1 test` and `make test` rc 0,
`blood/aros.sh aros-x86_64-dell` PASS; golden `h2_select`
222 checks pass under Blood. See
`raw/port/2027-01-02-blood-hd-diff.md`.
