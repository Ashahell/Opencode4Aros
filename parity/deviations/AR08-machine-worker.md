# AR08: the AROS machine worker: AmigaShell commands, merged output, Ctrl-C kills, no peer links

TypeScript: the home (`packages/core/src/machine/driver.ts`) sends a worker every `ToWorker` message in
`packages/core/src/machine/wire.ts`: file calls, processes (`start`, `stdin`, `attach`, `kill`, `release`) and peer
links, and expects each answered. The worker program is not in this monorepo; the test fixture
`packages/core/test/fixture/machine-worker.ts` stands in for it. A hello names Node's OS (`linux`, `darwin`, `win32`)
and may name a shell; with none the home runs every command as `sh -c`. Signals are `SIGTERM`, `SIGKILL` and `SIGINT`.

AROS: `ocworker` answers the file calls with the semantics of `packages/core/src/environment/local.ts` (stat does
not follow a final symlink, write makes parents, remove is recursive and quiet, mkdir makes parents, move into a
folder keeps the name). Its hello says `os: "aros"` and `shell: "AmigaShell"`, so the home sends
`["AmigaShell", "-c", line]` and the worker runs `line` through `SystemTags()`; any other argv is quoted and joined
into a Shell command line. The command's stdout and stderr go to one file and are all reported as `stdout`. Every
signal becomes Ctrl-C and Ctrl-D to the shell process running the command, so a command that never checks for a
break is not stopped, and an exit after a kill carries the command's return code, not a signal. Peer requests are
answered `ok: false`. Paths map between POSIX and AROS: `/VOL/a/b` is `VOL:a/b`; `/` alone has no AROS name and fails.
The worker turns off "insert volume" requesters, so a path on a volume that is not mounted fails at once. Besides
answering the home's pings, it pings the home whenever it has sent nothing for 15 seconds.

Reason: AROS has no `sh`, no fork and no POSIX signals; `SystemTags()` runs a Shell command line in a new shell
process, and a break signal is how AROS asks a command to stop. Peer links run over Iroh, which has no AROS port.
AROS has no single root, so the volume becomes the first path part. The home drops a link it has not heard from for a
whole 30-second ping interval, whatever it sent itself.
