# blood/ - Blood modules for the app

The app stays in C. Two modules are in Blood, both proven equal to the C: the diff
(`app/oc_diff.c`; `bd.blood` + `glue_diff.c`) and the event-stream parser (`ocore/src/oc_sse.c`;
`bs.blood` + `glue_sse.c`). The event queue and the connection policy stay in C.
## Build and test
`make BLOOD=1 <targets>` builds with the Blood modules into `build/host-blood`; plain `make`
builds the C ones exactly as before. `make BLOOD=1 test` runs the whole suite that way, `make
BLOOD=1 blood-locktest` the lock test. Every program that has the diff or the parser gets the
Blood one; only the *_tsan programs stay C. The Makefile builds the library with `~/.blood/bin/blood build --staticlib`
(BLOOD_JOBS=2, one Blood build at a time, 8 GB limit), emitting `ocb.h` next to it.
## AROS
After `make aros`, `blood/aros.sh aros-x86_64` (or `aros-x86_64-dell` with AROS_SDKROOT and
AROS_DEPS set) links the app, oclive and the lock tests with both modules into `build/blood/TARGET`
and checks as spikes/s17-blood-sse/app.sh: the C app made byte for byte, nothing defined
twice, bd_parse and bs_step present, then aros-gates, aros_lint, reloc32.py. Built, not run.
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
