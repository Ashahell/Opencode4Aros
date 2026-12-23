# The machine worker needed more stack than a Shell gives it

> Source: stack check of the AROS programs, 2026-12-23
> Collected: 2026-12-23
> Published: 2026-12-23

`oc_link_seal` and `oc_link_open` (`ocore/src/oc_noise.c`) each held a 65535-byte frame buffer on the
stack. `ocworker` calls both from its main task. Started from a Shell without a `Stack` command it has
AROS's default of 40960 bytes, so sealing or opening any message wrote below its stack, into memory
that belongs to something else. OpenCode asks for 262144 bytes and was not affected; OCUpdate links
the code but does not call it.

Fix: both allocate the buffer. `ocworker` now needs 32016 bytes, 8192 of them reserve.

Check: `ci/aros-stack.sh`, run by `make test` and `make aros`. It compiles the program sources with the
Vulkan4AROS gcc, because clang writes no call graph, and compares the deepest call chain of each program
and task with its stack. It fails on the old code. The numbers are gcc's, so an estimate for the clang
build. Calls through pointers and into libraries are not seen.

Not tested: a new `ocworker` on AROS. Whether this caused any hang seen earlier is not known.
Released builds up to this date have the old code.
