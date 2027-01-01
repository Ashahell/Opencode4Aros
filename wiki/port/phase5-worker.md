# Phase 5 Machine Worker

> Sources: project work log, 2026-12-04; project work log, 2027-01-01
> Raw: [Phase 5 worker log](../../raw/port/2026-12-04-phase5-worker-log.md); [Phase 5 processes log](../../raw/port/2026-12-04-phase5-processes-log.md); [Worker stack overflow](../../raw/port/2026-12-23-worker-stack-overflow.md); [Stack fix on AROS](../../raw/port/2026-12-23-worker-stack-fix-on-aros.md); [Output file](../../raw/port/2026-12-23-worker-output-file.md); [Permanent pairing](../../raw/port/2026-12-23-dell-permanent-pairing.md); [Native gcc log](../../raw/port/2026-12-04-native-gcc-log.md); [Phase 5 exit run](../../raw/port/2026-12-04-phase5-exit-run.md); [Phase 5 rest: identity, GNU tools and autostart](../../raw/port/2026-12-04-phase5-gnu-tools-autostart.md); [Dell autostart](../../raw/port/2026-12-04-phase5-dell-autostart.md); [Dell reboot](../../raw/port/2026-12-04-phase5-dell-reboot.md); [Stuck folder](../../raw/port/2027-01-01-stuck-folder-aros-shell.md)
> Updated: 2027-01-01

## Summary

Phase 5 turns an AROS machine into an OpenCode "machine": the engine runs on a host server, and the agent's tools read and write files on the AROS disk. Slice 1: `ocworker` dials the server's machine link, joins with a join string, sends a protocol-3 hello and serves every file call. Slice 2: it runs commands. On the host, on QEMU and on the Dell a model read and wrote files on the worker's disk and ran Shell commands there; a background command past its timeout was stopped on AROS with a break. Peer links are refused (deviation AR08). Exit run: on QEMU and on the Dell a model fixed a planted bug in an AROS C project on the worker's disk, built it there with the native gcc through the shell tool, and ran it: reply "sum_to(10) = 55". The rest of Phase 5 is done too. The identity lives in `ENVARC:OpenCode/`. The GNU tools are in `SYS:Developer/bin` and come first in the worker's path. A script makes the worker start at boot.

## How it fits together

- The server must run with `OPENCODE_FLAGS=machines`. `POST /api/experimental/machine {name, reach}` makes a join string; it expires after about 5 minutes and is spent on the first try, whatever happens next.
- `ocworker BASE|- JOIN|@FILE|- [IDFILE] [HOME=dir] [SECS=n] [ONCE]` keeps its Ed25519 seed in IDFILE, the pinned home key in IDFILE.home and the server address in IDFILE.url.
  - With no IDFILE given, the key is `ENVARC:OpenCode/machine.key` on AROS, or `~/.config/opencode/machine.key` (mode 600) on the host.
  - `ocworker - -` restarts a paired machine.
- The agent reaches a machine's files with paths like `aros:/RAM/mw/home/hello.txt` in its tools. The server's file routes take only local locations, so a machine folder cannot be opened as a location.
- `ocore/src/oc_mfs.c` holds the file calls with the semantics of upstream's local environment (write makes parents, remove is recursive and quiet, stat does not follow a final symlink). The home sends POSIX paths: `/VOL/a/b` becomes `VOL:a/b`; `/` alone has no AROS name.

## Processes

The worker's hello names `AmigaShell`, so the home sends `["AmigaShell", "-c", line]`; the shell tool's `workdir` names the machine (`qemu:/RAM/mw/home`). On AROS a runner process calls `SystemTags()` with the output going to a file in T:, which the worker reads as it grows; stdout and stderr arrive as one stream. A kill sends Ctrl-C and Ctrl-D to the shell process whose output is that file. Output is kept until the home releases the process, so it can be replayed after a reconnect. The host build uses fork and pipes, which the host tests use. The runner has its own CLI and puts `Developer:bin` first in its path, so `find`, `sort` and `date` are the GNU tools; see [GNU Tools on AROS](../aros/gnu-tools-on-aros.md). The shell stays AmigaShell, because abc-shell faults after a few dozen commands.

With OpenCode 2.6.7 the output of a command goes to a file the home names instead (`output-file`): the shell writes `HOME/.cache/opencode/shell/sh_*.out` itself, the worker only counts it, and the home reads it with file calls, also while the command runs. Proven on the host, QEMU and the Dell's FAT disk. Raw: [Output file](../../raw/port/2026-12-23-worker-output-file.md)

## Stack

- Until 2026-12-23 `oc_link_seal` and `oc_link_open` put a 65535-byte buffer on the stack, while a worker started from a Shell has 40960 bytes. Both now allocate it. `ci/aros-stack.sh` (in `make test` and `make aros`) checks every program and task against its stack. Raw: [Worker stack overflow](../../raw/port/2026-12-23-worker-stack-overflow.md)
- Proven on AROS with a 40960-byte stack: the 1.0.0 worker crashes the guest in 2 of 2 file copies, the new one copies intact in QEMU and on the Dell, where it is installed. Raw: [Fix on AROS](../../raw/port/2026-12-23-worker-stack-fix-on-aros.md)

## The Dell's permanent server

The Dell is machine "dell" of `opencode-dell.service`, a user unit on the build host (port 4197, own password in `~/.config/opencode-dell/env`, own data in `~/.local/share/opencode-dell`). The worker serves SYS:OpenCodeHome. Raw: [Permanent pairing](../../raw/port/2026-12-23-dell-permanent-pairing.md)

## Autostart

`dist/aros/ocworker-autostart HOME=<folder>` (`REMOVE` turns it off) does three things:
- It writes S:OpenCode-Run. This script waits for the AROSTCP port and then 10 s more, and runs `ocworker - -`.
- It writes S:OpenCode-Startup, which starts S:OpenCode-Run with `Run <NIL: >T:ocworker.log`.
- It appends three lines to S:User-Startup, once, and creates that file when it is missing (the Dell had none; `>>` does not create a file).

A worker started straight from S:User-Startup ran but never came online. With the wait, the QEMU guest was online 40 s after a reset. On the Dell (machine "dell5"), running `Execute S:User-Startup` by hand brought the worker online; T:ocworker.log held `link: welcomed as "dell5" (reconnect)`. After a real Dell reboot the worker retried while the server was down ("link: reconnecting in 3 s") and was online 5 s after the server and forward started.

## Lessons

- On the Dell's FAT disk a handle opened on an empty file never sees what another handle writes later; on RAM: it does. Open a file that someone else fills only once it is closed, and run file tests on the FAT disk too.
- A join decode wrote 33 bytes into 32-byte key buffers; on AROS the extra byte corrupted the worker's identity and the home refused every handshake without saying why. The Phase 0 spike has the same pattern, hidden by its stack layout.
- The home pings every 30 seconds and drops a link it has not heard from for a whole interval. On AROS links dropped that way until the worker answered pings itself; it now also pings after 15 seconds in which it sent nothing.
- On QEMU the link works over the e1000 NIC (10.0.3.2); over rtl8139 the join never got its welcome.
- A path on a volume that is not mounted opens an "insert volume" requester that nobody sees; it hung the QEMU guest's command agent. The worker sets `pr_WindowPtr = -1`.
- The keepalive must count what the worker sends, not what it receives: after a process the home sends attach and release, and a worker that counted those stayed silent past the home's 30-second interval.
- A process made with a bare `CreateNewProc` has no C library context; the runner calls dos.library only.
- SFS on the QEMU guest lost files written just before a `system_reset`: the worker read back as 65536 bytes. Wait about 20 s after writing before a reset.
- The Dell's FAT disk does the same with `C:Reboot`: a delete and rename made just before it were undone, and the old worker started again. With `Wait 25` before the reboot they held. Check the installed file after the reboot, not only before.
- A folder that stays "object is in use" after the worker in it has ended is an AROS bug, not ours: a Shell built before upstream `cd868a4738` (#2394, 2026-11-26) leaves one lock on the folder of the program that starts a command. The Dell's Shell is that old. With only that file in QEMU, a plain copy of `C:Run` and RexxMast show it too; with a newer Shell all folders delete normally. A restart clears the locks. The app's folder can be held for another reason, AROS's notification server: [Phase 4 Desktop Parity](phase4-parity.md#tabs-notifications-and-file-drop).
- Never send a command with `|` in it to a machine through its remote agent: the Shell takes it as a pipe. On the Dell one word was `find`, which opened the Find window, and the agent hung until someone closed it.

## Results

| Lane | Result |
|---|---|
| Host | `PASS mfs: 39 checks`; `PASS worker-live: 5 checks`; model run: `read:completed write:completed` |
| QEMU | `PASS mfs: 39 checks`; model run: reply "from the AROS worker", the new file printed "written by the model"; a 156000-byte file read in parts: `29 file calls`, `30 messages in 45 frames sent`, one link for 250 s |
| Dell | `PASS mfs: 39 checks`; model run: reply "from the Dell worker", `25 file calls`, `26 messages in 29 frames sent`, the new file printed "written by the model" |
| Host, processes | `PASS mproc: 19 checks`; model run `shell:completed`, reply "shell-ok" |
| QEMU, processes | `PASS mproc: 15 checks`; `type hello.txt` through the model; a background `Wait 60` stopped by its timeout: `"exit": 5, "timeout": true`, "Shell: ***Break"; one link for 240 s |
| Dell, processes | `PASS mproc: 15 checks`; the same two runs; one link for 200 s |
| Gates | `PASS gates: 21 file(s), r12=0, libpthread absent` for both AROS builds |
| QEMU, exit run | model edited `util.c` (`i < n` to `i <= n`), built with `Developer:bin/gcc -o sumdemo main.c util.c` (exit 0), ran `sumdemo`: reply "sum_to(10) = 55" |
| Host, identity | `PASS worker-live: 8 checks, 0 failure(s)` (default identity, key mode 600, restart with `- -`) |
| QEMU, GNU tools | a model ran `grep -n`, `sed`, `date +%Y` and `diff` through AmigaShell, all with GNU output ("2:find me here", "ONE two", "2026", "1,2c1,3"); `find . -name "*.txt"` gave "(no output)" (AmigaShell `*` escape) and `ls \| wc -l` failed (no pipes) |
| QEMU, autostart | after a reset `link: welcomed as "qemu5" (reconnect)` in T:ocworker.log |
| Dell, GNU tools | `wc`, `sort`, `ls -l`, `find -exec`, `xargs` (no vfork), `date` from AmigaShell |
| Dell, exit run | the same edit, build and run: reply "sum_to(10) = 55"; `PASS worker: machine dell, 1 link(s), 34 file calls, 3 processes, 4 output messages, 0 refused, 45 messages in 45 frames sent` |

Not yet proven live: a message from the home in more than one piece (a write over 65,518 bytes); stdin through `PIPE:` on AROS; an attach after a reconnect while a process runs.

## Open points

- A command that fills the disk on AROS is not reported as `outputError`: the shell writes the file itself.
- abc-shell faults after a few dozen commands, so AmigaShell is the worker's shell.
  - AmigaShell lacks pipes and POSIX quoting.
  - The fixes belong in AROS: processes made per command, and fd.library numbering.

## See Also

- [Machine Link Protocol](../opencode/machine-link-protocol.md)
- [Native gcc Toolchain on AROS](../aros/native-gcc-toolchain.md)
- [GNU Tools on AROS](../aros/gnu-tools-on-aros.md)
- [Phase 4 Desktop Parity](phase4-parity.md)
- [Phase 0 Results](phase0-results.md)
