# The worker's output-file capability: commands with OpenCode 2.6.7

> Source: upstream/packages/core/src/machine (wire.ts, driver.ts), shell.ts, test/fixture/machine-worker.ts @ 2.4.5; host, QEMU and Dell runs, 2026-12-23
> Collected: 2026-12-23
> Published: 2026-12-23

Before: OpenCode refuses every command, "worker does not support output-file".

What the home expects:
- `hello.capabilities` holds "output-file"; it sends `start.outputFile`, an absolute path.
- The worker creates that file, parents included, and refuses an existing one ("File exists") or a path
  that is not absolute, with `failed`.
- stdout and stderr go to it merged. No `output` messages. `exit` carries `bytes`, `lines` (newlines) and,
  when writing failed, `outputError`; later output is then dropped and the process runs on.
- The home reads the file with its ordinary file calls, also while the command runs. It puts it in
  HOME/.cache/opencode/shell/sh_*.out.

What the worker does:
- AROS: the file is the shell's output handle instead of the T: file. The worker reads it only to count.
- Host: one pipe for both streams; the worker writes the file (mode 0600).
- AROS limit: a command that runs into a full disk is not reported as `outputError`; the worker does not
  see the shell's failed writes.

Tested (free model deepseek-v4.1-flash-free, server 2.6.7, worker with a 40960-byte stack):

| Command | Host | QEMU (RAM:) | Dell (SYS:, FAT on USB) |
|---|---|---|---|
| merged streams, 108902 bytes, exit code 3 | pass | | |
| List of a file, 87 bytes | | pass | pass |
| Type of a 202800-byte file | | pass, 202800 bytes | pass, 202800 bytes |
| Quit 10: exit code 10, no output | | pass | pass |
| Wait 60 stopped by its timeout | | pass, code 5 | |
| output read while the command runs | | | pass ("first-line" before "second-line") |

- test_mproc: host 29 checks, AROS 23 checks (QEMU RAM:, Dell SYS:), 0 failures. test_worker.sh: 8 checks.
- Stack: ocworker 32048 of 40960 bytes with the reserve.
- In an AROS Shell line `*n` is a newline only inside quotes.
- ocworker 10222400 bytes, sha256 f49343dd3918...; built with `AROS_SDKROOT=build/sdk-llvm` (clang 20.1.0).
- Installed on the Dell as SYS:Utilities/OpenCode/ocworker. The first swap was lost: `C:Reboot` came right
  after the delete and rename, and the FAT disk came back with the old directory. Repeated with `Wait 25`
  first, it held. Kept beside it: ocworker.stackfix (587e4beb3c89...) and ocworker.100 (1.0.0).
