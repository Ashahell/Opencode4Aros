# The app's live test passes on the Dell against OpenCode 2.6.7

> Source: project work log, 2026-12-30
> Collected: 2026-12-30
> Published: 2026-12-30

The Dell E6320, AROS ABIv1, about 07:57. The fixed `tests/live/test_app.c` (commit 12ac3a2) with a log line per check, sent to
the host by UDP and flushed to the Dell's USB stick. Throwaway `opencode serve` 2.6.7 on the host.

- A program started by the Dell's agent has 200000 bytes of stack, as in the QEMU runs that hung. The old test needed 206464.
- Live test, one run, started through the agent from a script with `Stack 1048576`: 129 of 129 checks, 0 failures, about 7 s.
- The log on the stick and the host's copy are identical, 132 lines. So are the two copies of the log of the hang at 07:05,
  123 lines, read back after the power cycle.
- Afterwards the usual programs were running, and the agent and the permanent worker were connected.
- AROS says the test returns with unfreed signal 0x10000. It does so in QEMU too. Not traced.

Not run on the Dell against 2.6.7: the app window, ARexx, `oclive`, new work for `ocworker`. They passed in QEMU on 2026-12-29.
