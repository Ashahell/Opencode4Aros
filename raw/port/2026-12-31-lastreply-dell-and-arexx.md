# LASTREPLY on the Dell and from real ARexx scripts

> Source: project work log, 2026-12-31
> Collected: 2026-12-31
> Published: 2026-12-31

Follows [The LASTREPLY limit](2026-12-31-lastreply-limit.md), which had left these two open. The code is commit 174e0a0. The server was OpenCode 2.6.7 with a scripted model whose replies have an exact length and many umlauts. The app under test ran from `RAM:`; the installed 1.0.2 on the Dell was not touched and still has the old cut.

## The Dell, with our own test program

`tests/aros/ocrexx.c` as the sender, one run:

| Reply, bytes after conversion | LASTREPLY | COPY REPLY |
|---|---|---|
| 100 | 0, every byte equal | 100 bytes, read back 100 |
| 4097 | 0, every byte equal | 4097 bytes, read back 4097 |
| 65535 | 0, every byte equal | 65535 bytes, read back 65535 |
| 65536 | 10, empty result | 65536 bytes, read back 65536 |

## A real ARexx interpreter

Neither the aros-x86_64 image nor the Dell has one: `SYS:Rexxc/rx`, `rexxsyslib.library` and `rexxsupport.library` are there, RexxMast and `regina.library` are not, so `rx` cannot run a script.

Regina 3.5 was built from the AROS contrib repository (github.com/aros-development-team/contrib, commit 172138114ad7cb09d94ba2978df9212e870ead33, folder `regina`), outside AROS's own build system, with this project's two SDKs. The library glue comes from the SDK's `genmodule` (writelibdefs, writefiles, writeincludes on `regina.conf`). `regina.library` links with `-nostartfiles`, the generated start and end objects first and last, and `-lposixc_rel -lstdc_rel -lstdcio_rel -llibinit`. RexxMast links against the generated stubs. aros_lint: 0 ERR, 0 WARN on each. Everything is in `build/regina` (git-ignored); it is not part of the app.

How it was started: `RexxMast` from a script with `Stack 1048576`, with `regina.library` in a `Libs` folder beside it. AROS looks in `PROGDIR:Libs`, so no assign has to change.

Two scripts, started with `rx`: the `ask.rexx` example taken unchanged from `docs/OpenCode.md`, and one that asks for each length, checks RC and saves RESULT to a file. The files were compared with what the model sent.

| Reply, bytes after conversion | The fixed app | Published 1.0.2 (aros-x86_64, QEMU) |
|---|---|---|
| 100 | RC 0, every byte equal | RC 0, every byte equal |
| 4097 | RC 0, every byte equal | RC 0, 3465 bytes |
| 65535 | RC 0, every byte equal | RC 0, 3465 bytes |
| 65536 | RC 10, RESULT not set | RC 0, 3465 bytes |
| 100 again | RC 0, every byte equal | RC 0, every byte equal |

- The fixed app gave these results on aros-x86_64 in QEMU, on aros-x86_64-dell in QEMU (4 processors, three runs) and on the Dell (one run).
- 3465 bytes: the old app cut 4095 bytes of UTF-8 and converted afterwards.
- `ask.rexx` printed the whole 500-byte reply in every run, with 1.0.2 as well.
- No crash lines in the serial logs of the VMs; the Dell went on working, its settings and its worker unchanged.

## Lessons for ARexx tests

- `Assign LIBS:` with no target REMOVES the assign. The Dell's submit tool refuses it; use `Assign LIST` to look.
- Regina's `CLOSE` did not free the logical file name in our script: a second `OPEN('f', ...)` returned 0. Use a new name for each file.
- On Ctrl-C RexxMast signals its server task `RexxMaster` and returns at once, while that task may still run code of the program that is ending. The tests signalled `RexxMaster` first, waited until it was gone, and ended RexxMast then.
- On the Dell the empty test folder in `RAM:` could not be deleted afterwards ("object is in use"). The cause was not looked for; Regina holding a lock is a guess. A restart clears it.

## Not done

- The path where memory runs out during the conversion.
- An interpreter built by AROS's own build system.
- A long run, or several scripts at once.
