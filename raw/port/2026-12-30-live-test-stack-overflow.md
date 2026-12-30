# The app's live test overflowed its stack and hung the Dell

> Source: project work log, 2026-12-29 and 2026-12-30
> Collected: 2026-12-30
> Published: 2026-12-30

`main()` in `tests/live/test_app.c` held its row and item arrays on the stack: 194856 bytes with clang, 194400 with gcc.
Started through the remote agent it overflowed the stack, damaged AROS's memory lists and hung the machine.
Only the test was at fault. The app, `ocworker` and OCUpdate do not contain this code.

## On the Dell

- 2026-12-29, about 20:30: silent hang during the test; no error box; later no answer to ping. All output was in RAM: and lost.
- 2026-12-29, 23:43: a small program wrote 50 log lines and reset the machine at once. No log was left, and the machine had to
  be rebooted by hand. Why it did not come back by itself is not known.
- 2026-12-30, 07:05: second hang, with a log that survived: 123 lines, the last one just before the pairing check. Ping and TCP
  acknowledgements went on, programs did not. The mouse moved, and there was a grey error box without text.

## In QEMU

The Dell's kernel, boot files, e1000 driver and C libraries, 4 CPUs, an agent build with the features the Dell's agent
reports, and a paired `ocworker`. The test was started through the agent.

| Test | Stack | Result |
|---|---|---|
| old | the agent's, 200000 | hung in the first run, in 2 of 2 VMs, after its last check |
| old | 1048576 | 10 runs, no hang |
| fixed | the agent's, 200000 | 14 runs in 2 VMs, no hang |
| fixed | 40960 | 2 runs, no hang |

Stack really used, from a painted stack: old 200032 bytes before pairing and 206464 at the end; fixed 8048 and 14480.
On a server that is used again two checks fail from the second run on, because it still has the earlier sessions.

In a hung VM, CPU 0 was in `KrnSpinLock` under `AllocMem` under `UserAlert` under `FreeMem`: AROS found the damaged memory list
while it held the memory lock, and showing the alert needs memory, so it waited for itself. That fits an error box without text.

Earlier VM runs of the same test never hung, because their script set a stack of 1048576.
The stack the Dell's own agent gives was not read, and the fixed test has not run on the Dell.

## Fix

- The arrays are static. gcc's estimate for the test is now 28032 of 40960 bytes, reserve included.
- `ci/aros-stack.sh` also checks `test_app`, `oclive` and `ocstress` against 40960. On the old test it reports
  206912 of 40960 bytes and fails.

## Logging that survives

AROS's FAT driver keeps writes in memory for a second or more, so open, write and close alone lose the log on a reset.
What worked: send each line to the host by UDP, then append it to the file, close, and send ACTION_FLUSH to the volume.
With the VM's power cut at three points of the test, the host had every line and the disk one line less.

## Seen on the way, not explained by this

- Three programs starting and exiting at once, with no network use, crashed or hung AROS in 3 of 3 runs, mostly in
  `posixc.library`'s `__init_fd`. A stock single-processor AROS did it too. AROS pull request 2904 (open on 2026-12-29)
  describes that crash.
- The network card made no difference: 400 of 400 runs of the test passed on the emulated Intel card.
