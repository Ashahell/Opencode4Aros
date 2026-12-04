# Phase 5 slice 2 log: processes on the AROS machine worker

> Source: project work log (this repository) and upstream sources in `upstream/packages` (v2.4.3)
> Collected: 2026-12-04
> Published: 2026-12-04

## Upstream facts used

- `packages/core/src/machine/driver.ts`: `rules(hello)` gives `shell: hello.shell ?? "sh"`; the comment says the driver "runs only argv, cwd and env, under the shell the worker names: `sh -c` when it names none". A start is `{type:"start", stdin, id, argv: [command, ...args], cwd, env}`; the worker's own environment is the base and the server's never crosses.
- `packages/core/src/shell/select.ts` `args(file, command)`: `["-c", command]` for any shell not named cmd, a PowerShell or zsh.
- `packages/core/src/machine/wire.ts`: replies `started {id, pid}`, `failed {id, request: start|attach|kill, message}`, `output {id, offset, stream: stdout|stderr, data}` (offset counts the merged stdout and stderr), `stdin {id, req, ok}`, `exit {id, bytes, code}` or `{id, bytes, code: null, signal}`. "Starts the process and attaches to its output from byte 0." An attach "Sends output from byte `from` on, then the exit once every byte is sent." A release is "Sent once the home has the process's exit". The hello lists every process the worker still holds.
- The shell tool's `workdir` takes a machine path (`qemu:/RAM/mw/home`). A foreground command that passes its timeout "moves to the background"; a background command that passes its timeout is stopped. A background command's output is written to the machine at `.cache/opencode/shell/<id>.out` under the workdir.

## What was built

- `ocore/src/oc_mproc.c`: one process API with two back ends. Host: fork/exec with stdout, stderr and stdin pipes, process groups, `waitpid`. AROS: a runner process (`CreateNewProc`) calls `SystemTags()` synchronously with `SYS_Input` (NIL: or a `PIPE:`), `SYS_Output` and `SYS_Error` on one file in T:, and `NP_CurrentDir`; the worker reads that file as it grows. A kill finds the shell process whose `pr_COS` is that file (`FindCliProc` over `MaxCli()`) and sends `SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D`. The runner calls dos.library only: a raw `CreateNewProc` process has no C library context. Output is kept until release so an attach can replay from any offset.
- `worker/ocworker.c`: start/attach/kill/stdin/release, output in 32768-byte pieces, the exit after the last byte, the hello lists held processes, `shell: "AmigaShell"` on AROS.
- `tests/unit/test_mproc.c`: 19 checks on the host, 15 on AROS (no stderr or stdin checks there).

## Bugs found

- An unknown volume (`/nonexistent_oc_dir/x` maps to `nonexistent_oc_dir:x`) made AROS open an "insert volume" requester nobody could see; the test, and the guest's command agent with it, hung until the guest was reset. Fix: `pr_WindowPtr = -1` in the worker and the AROS tests.
- An unknown command in an AmigaShell line returned code 0 through `SystemTags()`; the failure check now uses `Quit 10`.
- The keepalive counted messages from the home as activity, so after a process (when the home sends attach and release) the worker could stay silent for over 30 s and the home closed the link every 30 s: `link: closed by the home (-1: Server returned nothing (no headers, no data))`. Fix: the keepalive counts the worker's own sends and pings after 15 s of silence; afterwards host, QEMU and Dell runs held one link.
- AROS prints the volume name in `cd` output: "RAM Disk:mw" for RAM:mw.

## Results

- Host: `PASS mproc: 19 checks, 0 failure(s)`; `PASS worker-live: 5 checks, 0 failure(s)`; the full `make test` passes. A model ran `echo shell-ok; cat hello.txt` through the worker: `tools shell:completed`, reply "shell-ok" and "from the worker".
- `make aros`, `make aros-dell`: `PASS gates: 21 file(s), r12=0, libpthread absent`.
- QEMU: `PASS mproc: 15 checks, 0 failure(s)`; `PASS mfs: 39 checks, 0 failure(s)`. A model ran `type hello.txt`: reply "from the AROS worker". A background `Wait 60` with timeout 5000 was stopped: `"exit": 5, "timeout": true`, output "Shell: ***Break". Worker: `PASS worker: machine qemu, 1 link(s), 9 file calls, 3 processes, 2 output messages, 0 refused, 18 messages in 18 frames sent`.
- Dell: `PASS mproc: 15 checks, 0 failure(s)`; `PASS mfs: 39 checks, 0 failure(s)`. A model ran `type hello.txt`: reply "from the Dell worker". The background `Wait 60` was stopped: `"exit": 5, "timeout": true`, "Shell: ***Break". Worker: `PASS worker: machine dell, 1 link(s), 5 file calls, 2 processes, 2 output messages, 0 refused, 12 messages in 12 frames sent`.
- Not proven on AROS: stdin through `PIPE:`; an attach after a reconnect while a process runs.
- Neither the QEMU image nor the Dell has a native C compiler: `Which gcc` and `Which make` returned 5, `Development:` is not assigned, `SYS:Development/bin` does not exist.
