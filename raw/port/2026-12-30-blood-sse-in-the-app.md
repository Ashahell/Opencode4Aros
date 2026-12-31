# The Blood event-stream parser inside the app, in a VM

> Source: project work log, 2026-12-30
> Collected: 2026-12-31
> Published: 2026-12-30

Spike s17's parser linked into the real OpenCode app in place of `ocore/src/oc_sse.c`, as an opt-in test build. C stays the
default; the Makefile and the app's sources did not change, and no release uses this.

## The build

`spikes/s17-blood-sse/app.sh TARGET`, for `aros-x86_64` and `aros-x86_64-dell`, with Blood 0.0.27.

- The same link line without the Blood parts makes a file byte-identical to the Makefile's app, so the parser is the only difference.
- `aros_lint`: 0 ERR, 0 WARN on `OpenCode`, `oclive` and `tasktest`; no range-limited relocations; `ci/aros-gates.sh` passes.
- App size on aros-x86_64: 11159520 bytes with Blood, 10707408 with C. On aros-x86_64-dell: 11161560 and 10709400.

## One task at a time

On AROS Blood's thread-locals are ordinary globals, so two tasks must not be inside Blood at once. The app parses the stream only
in its network task. `glue.c` now has a guard: a second task that comes in gets a failed stream, which `oc_net` answers with a
reconnect. The callbacks run outside the guard.

After this change the Linux gates were run again and pass: `test_sse` 134 checks, `fuzz_sse` 196 inputs, `difftest` 140988 streams
with 0 differences (also under ASan/UBSan), and 12807 differences with one rule broken on purpose.

## In the VMs

QEMU, OpenCode server 2.6.7, a scripted model.

| Check | aros-x86_64 | aros-x86_64-dell |
|---|---|---|
| `tasktest`: 30 tasks in turn, a stream of 2001 events and 1412889 bytes | 0 wrong | 0 wrong |
| Stack used: Blood; C | 1432; 1216 bytes | 1432; 1288 bytes |
| `tasktest`: two tasks at once, 400 streams | 121 refused, 0 wrong | 192 refused, 0 wrong |
| App over ARexx, a long streamed reply, C then Blood | both pass | both pass |
| `oclive` with Blood through a proxy that cuts, refuses and stalls, 110 s | 7 reconnects, 12 checks, 0 failed | 8 reconnects, 14 checks, 0 failed |
| Terminal lines echoed in that storm | 23 of 23 | 24 of 24 |

- The network task's stack is 262144 bytes.
- In both versions of the app the transcript was 21840 bytes and 308 lines, and the first 3796 bytes of the reply matched the
  original exactly. The rest of the reply was not compared.
- The storm ran `oclive`, the stream test program, not the app window. It skipped 8 and 6 checks, by design, when an event arrived
  beside the list it compares.
- No crash lines in the serial logs.

## Found on the way

ARexx `LASTREPLY` returned only the first 3796 bytes of the long reply, with the C parser too: the app's ARexx result buffer is
4096 bytes (`app/aros/opencode.c`). The user guide does not say so. Not changed.

## Not done

The Dell, a run of an hour or more, and speed inside the app.
