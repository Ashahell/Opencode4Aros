# blood/ - Blood modules for the app

This branch moves the app to Blood, with as little C as possible. Four modules are in the app so far, all proven equal to the C: the diff
(`app/oc_diff.c`; `bd.blood` + `glue_diff.c`), the event-stream parser (`ocore/src/oc_sse.c`;
`bs.blood` + `glue_sse.c`), the -lh5- decoder with its CRC-16 (`ocore/src/oc_update.c`;
`bl.blood` + `glue_lh5.c`, compared by `lh5test.c`) and the websocket URL builder
(`ocore/src/oc_ws.c`; `bw.blood` + `glue_ws.c`, only `oc_ws_url` is left out under
`OC_BLOOD`). The session store, the form helpers (`app/oc_form.c`; `bf.blood`), the local settings document (`ocore/src/oc_local.c`; `bo.blood`), the pure half of the protocol runtime (`ocore/src/oc_rt.c`; `br.blood`) and the store-free view helpers (`app/oc_view.c`; `bv.blood`) and the pure half of the file worker (`ocore/src/oc_mfs.c`; `bm.blood`), the SSE batches and connection policy (`ocore/src/oc_sse.c`; `be.blood`), and the unified-patch rows (`app/oc_diff.c`; `bd.blood`) are ported too, but not in the app yet (below). The event queue, the connection policy and the rest of the updater are still C.
## Build and test
`make BLOOD=1 <targets>` builds with the Blood modules into `build/host-blood`; plain `make`
builds the C ones exactly as before. `make BLOOD=1 test` runs the whole suite that way,
`make BLOOD=1 blood-locktest` the lock test, `make BLOOD=1 blood-lh5test` the decoder
comparison. Every program with one of those three gets the Blood one (test_update, ocupdate,
replay_update, replay_lha); only the *_tsan and fuzz_ programs stay C. The Makefile builds
the library with `~/.blood/bin/blood build --staticlib` (BLOOD_JOBS=2, one Blood build at a
time, 8 GB limit), emitting `ocb.h` next to it.
## AROS
After `make aros`, `blood/aros.sh aros-x86_64` (or `aros-x86_64-dell` with AROS_SDKROOT and
AROS_DEPS set) links the app, OCUpdate, oclive, lh5test and the lock tests with all three
modules into `build/blood/TARGET`, checking as s17's app.sh: the C app and OCUpdate byte for
byte, nothing defined twice, bd_parse, bs_step, bl_unpack, oc_lh5_unpack present,
oc_lha_unpack once, then aros-gates, aros_lint, reloc32.py. Built, not run.
## The session store
`bt.blood` is the whole of `ocore/src/oc_store.c`; `bj.blood` holds its JSON, numbered nodes edited
in place as the C does with jansson. Blood does not let C keep a Blood object, so the store is for
Blood code only: no glue, no exports, and not in the app until the app logic is in Blood too.
`make BLOOD=1 blood-storetest` runs both stores over the same scenarios (`storecases.py`,
`storerun.c`, `storerun.blood`) and compares state and requests after every step. One known
difference: a session id over 95 bytes cut inside a non-ASCII character. `cd blood && blood test`
runs the tests by name.
`bo.blood` holds the `oc_local.c` document operations (load normalization, server add/replace/
remove, picks, POSIX path) over `bj.Doc`, tested against `tests/net/test_core.c`'s `oc_local`
scenario; the file load/save stays in C, as the document cannot be kept by C.
`br.blood` holds the `oc_rt.c` pure half: percent-escaped path/query building as plain `str`,
and scalar decoders/encoders over `bj.Doc` (including the JS safe-integer rule), tested against
`tests/unit/test_rt.c`; the arena and `oc_call` stay in C (pointers and the transport hook).
`bv.blood` holds the store-free `oc_view.c` helpers: count formatting, text/``` block rendering,
tool summaries, session/used choices, history, location path handling, status/permission/
pending rendering, last-reply extraction, and the transcript builder
(tool cards, reasoning, shell, toggles and line anchors), tested against
`tests/unit/test_view.c`; the store-backed rows and pickers stay in C.
`bm.blood` holds the `oc_mfs.c` pure half: path normalization, POSIX <-> native
mapping (`~`, AROS volumes), `join`/`base_name`, and base64 via `std.enc`, tested
against `tests/unit/test_mfs.c`; the file calls stay in C (POSIX/OpenSSL). The
four exported pure functions (`oc_mfs_native`, `oc_mfs_posix`, `oc_b64_encode`,
`oc_b64_decode`) are wired in via `glue_mfs.c` under `OC_BLOOD`.
`bw.blood` holds `oc_ws_url`: http(s) base -> ws/wss URL with path joining and
query-pair replace/drop/append, escaping via `br.put_escaped`, tested against
`tests/net/test_ws.c`; the socket code stays in C (curl, tasks, locks). It is
wired in: `glue_ws.c` packs the C query pairs for the `bw_url` export, and
`oc_ws_url` is left out of `oc_ws.c` under `OC_BLOOD`.
`bu.blood` holds the `oc_update.c` pure halves: settings, feed URL, feed JSON,
version comparison, host range, path safety and LHA byte helpers, tested
against `tests/unit/test_update.c`; downloads, the signed message and
verification stay in C. The string decisions (`oc_update_cfg_set`,
`oc_update_feed_url`, `oc_version_cmp`, `oc_update_host_check`) are wired in
via `glue_update.c` under `OC_BLOOD`, over byte cores so fuzz input never
goes through `into_str_lossy`.
`be.blood` holds the `oc_sse.c` batches and connection policy: delta merging
over `bj.Doc`, the bounded batch queue, and the reconnect policy on a fake
clock, tested against `tests/unit/test_sse.c`; the byte parser stays in `bs`
and the network task in C. `bd.blood` holds `oc_diff`: unified patches as
rows with side-by-side pairing and plain-text numbering, tested against
`tests/unit/test_diff.c`; the drawing stays in C.
## The lock rule
On AROS Blood's thread-locals are ordinary globals: two tasks must never be inside Blood at
once. ocb_enter()/ocb_leave() (ocb_lock.c) guard every Blood call: taken just before it,
`blood_last_trap_code()` read while holding it, released before any callback, malloc or
realloc. locktest.c runs diff and parser in two tasks about 5 s: PASS needs highest-inside 1,
>= 1000 calls each and no differing result; -DOCB_NO_LOCK must fail with 2, which proves it.
## Adding the next module
Write `xx.blood` here with C-callable functions; add `glue_xx.c` presenting the existing C
interface (the glue owns every buffer; check the trap code under the lock); wrap the C in
`#ifndef OC_BLOOD`; add the object to libocbglue.a; prove equality with the C first.
