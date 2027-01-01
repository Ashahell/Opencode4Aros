# The folder that stays "in use" on the Dell: a lock leak in the AROS Shell

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

On the Dell `RAM:rx` (RexxMast), `RAM:n8` and `RAM:p4/OpenCode` (ocworker) could not be deleted after the programs in them had ended:
"Not Deleted: object is in use". Cause: the Dell's `L:UserShell-Seg`. Neither ocworker nor our Regina build is at fault.

## Cause

`CreateNewProc()` gives a new process a DupLock of its creator's `pr_HomeDir`. The Shell's startup macro `AROS_CLI`
(`compiler/include/dos/cliinit.h`) set `pr_HomeDir` to BNULL without unlocking it, so every `Run` and `SystemTags()` left one lock on the folder
of the program that started it, until a restart. Upstream fixed it in `cd868a4738`, "dos/cliinit.h: AROS_CLI releases the inherited home dir
lock (#2394)", dated 2026-11-26; its message also names RexxMast, which starts a process per ARexx message. On the Dell `Run` is dated
25.11.2026 and `Execute` 24.11.2026. In the Dell's Shell the compiled `ShellStart` lacks the `UnLock` call before that field is cleared; in a
newer build it is there.

Dell's `UserShell-Seg`: 43008 bytes, SHA-256 6d5e97767e8127db16598ab947893d0d501ac1aa8f239d6a5a066e13e8d6ec74.

## On the Dell

A read-only lister printed the home and current folder of every process: 64 tasks, 42 processes, none in the three folders. No assign and no
command path pointed there either. So the lock had no living owner. The three folders were empty.

## In QEMU

Every guest had the Dell's kernel, boot packages and remote agent; the rest came from the nightly of 2026-12-10, apart from the files named.

| Files from the Dell | What ran | Deleting its folder |
|---|---|---|
| none | ocworker: no command, one command, all 8 steps of the Dell run | deleted |
| Shell, `Run`, `Execute` | ocworker: one command, all 8 steps | object is in use |
| Shell, `Run`, `Execute` | a copy of `C:Run` in its own folder, starting `C:List` | object is in use |
| Shell | the same | object is in use |
| `Run`, `Execute` | the same | deleted |
| none, Shell from our build of 2026-12-31 | the same | deleted |
| Shell | RexxMast, two scripts that only print | object is in use |
| Shell | RexxMast, a script that also runs a Shell command | object is in use |
| none, Shell from our build of 2026-12-31 | RexxMast, the same scripts | deleted |

RexxMast without a script: deleted with both Shells, but it may not have started, so that says nothing. The ARexx runs used small scripts
without the app; on the Dell the scripts talked to the app.

A first theory was wrong: a DOS handler that a program is the first to open also keeps that program's home folder locked (seen with `PRT:`,
`SER:` and `PAR:`), but on the Dell no process held the folders.

## The remote agent hung by a `|`

A `List` command with `|` in its pattern was sent to the Dell's agent. This Shell reads `|` as a pipe, so each word between became a command,
and `find` opened the AROS Find tool. The agent waited until that window was closed; closing it freed the agent, in QEMU and on the Dell.
A second agent started beside it connects but cannot run commands, because both write to `RAM:agent_exec.out`.

Not tested: a system with the fix on the Dell itself.
