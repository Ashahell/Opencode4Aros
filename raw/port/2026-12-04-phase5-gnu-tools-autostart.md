# Phase 5 rest: identity, GNU tools and autostart on AROS

> Source: project work log (this repository): worker/ocworker.c, ocore/src/oc_mproc.c, ci/gnutools-build.sh, ci/gnutools-shim.c, ci/nativegcc-pthread.c, ci/patches/findutils-4.11.0-oc-spawn.diff, dist/aros/ocworker-autostart
> Collected: 2026-12-04
> Published: 2026-12-04

## Identity

- `ocworker BASE|- JOIN|@FILE|- [IDFILE] [HOME=dir] [SECS=n] [ONCE]`. With no IDFILE the key is `ENVARC:OpenCode/machine.key` on AROS (the folder is made) and `~/.config/opencode/machine.key` on the host (mode 600). IDFILE.home keeps the pinned home key, IDFILE.url the server address joined; BASE `-` reads IDFILE.url, so `ocworker - -` restarts a paired machine.
- Host: `PASS worker-live: 8 checks, 0 failure(s)` (default identity join, key mode 600, `.home` and `.url` stored, restart with `- -` logs "(reconnect)").
- QEMU: paired as machine "qemu5" with the default identity; `List ENVARC:OpenCode` showed `machine.key.url`, `machine.key.home` and `machine.key`; `ocworker - - HOME=RAM:home` logged `link: welcomed as "qemu5" (reconnect)`.

## GNU tools build

- Sources: coreutils-9.11, grep-3.12, sed-4.10, diffutils-3.12, patch-2.8, findutils-4.11.0 from ftp.gnu.org, signatures good; AROS diffs and abc-shell from a sparse clone of aros-development-team/contrib (commit 3c1817d6).
- `ci/gnutools-build.sh [SDK] [PKG...]`: `PASS gnutools sdk: 112 programs` and `PASS gnutools sdk-dell: 112 programs`. The tar for QEMU is 24412160 bytes; for the Dell 24535040 bytes. Installed with `ocfetch -x ... SYS:` into `SYS:Developer/bin`.
- Linked with `-nix`: the tools take POSIX paths (`/RAM/t1.txt`) and AROS paths (`RAM:t1.txt`).

## AROS C library gaps met, and the fixes

- A probe printed "t=%td j=%jd z=7 ll=8 hh=%hhd": printf lacks `t`, `j`, `hh`. diff -u printed "@@ -%td,%td +%td,%td @@". Fix: `ci/gnutools-shim.c` reached with `-Wl,--wrap=` for the printf family and the `__posixc_` names posixc headers use.
- `diff -u` crashed in `__strftime_internal`: AROS localtime leaves tm_zone NULL. Fix: `ac_cv_member_struct_tm_tm_zone=no`.
- `ls -l` printed no month name: AROS nl_langinfo has no month or day items. Fix: `ac_cv_func_nl_langinfo=no ac_cv_header_langinfo_h=no`; ls then showed "Dec  4".
- `wc` faulted: "Task Developer:bin/wc, Error 0x8100000E - Stack extends out of range". A probe printed "stack 200000 bytes" when run by the spike agent with and without `-nix`: AROS startup.o has no `__stack` variable, so `int __stack = 8 << 20` in the shim did nothing. Fix: a PROGRAM_ENTRIES entry at priority -5 in `ci/nativegcc-pthread.c` (before stdc's entry at 0, which sets up exit) swaps to an 8 MB stack with NewStackSwap when the stack is smaller. The probe then printed "stack 8388608 bytes"; `wc -l /RAM/t1.txt` printed "3 /RAM/t1.txt".
- `patch` stopped at a "Please insert volume "dev" in any drive" requester: gnulib's getrandom reads /dev/urandom, which posixc maps to volume `dev:`. Fix: a getrandom in the shim and `ac_cv_func_getrandom=yes`; patch then printed "patching file a.txt".
- `sort` failed with ": close failed: t1.txt: Bad file number": gnulib replaced fclose (its fflush test cannot run when cross-building). Fix: `gl_cv_func_fflush_stdin=yes gl_cv_func_fclose_stdin=yes`.
- `xargs` stopped at "Please insert volume "proc" in any drive"; with requesters off it waited forever: it used vfork and a close-on-exec pipe that never closed on AROS (and vfork faults on the Dell's SMP kernel). Fixes: a program entry in the shim sets pr_WindowPtr to -1 for the tool and puts the old value back; `ci/patches/findutils-4.11.0-oc-spawn.diff` makes xargs and find -exec run commands with SystemTags through `__gnushim_spawnvp`, which fails a line over 480 bytes with E2BIG so xargs passes fewer arguments.
- Still on vfork after this: timeout, split --filter, sort --compress-program and install -s.

## Checks

- QEMU, through `Developer:bin/sh` scripts, one line each: `wc -l < t1.txt` gave "3"; `ls t*.txt | wc -l` "2"; `cat t1.txt | grep -c o` "2"; `sed -n 2p t1.txt` "three"; `diff t1.txt t2.txt && echo same` "same"; `diff -u` then `patch a.txt < ab.diff` "patching file a.txt"; `find . -maxdepth 1 -name 't*.txt' | sort` "./t1.txt" "./t2.txt"; `sort t1.txt | uniq | tr a-z A-Z | head -2` "FOUR FIVE SIX" "ONE TWO"; `sed -i 's/one/ONE/' t2.txt` then "ONE two".
- Dell, from AmigaShell: `wc RAM:t1.txt` " 3  6 28 RAM:t1.txt"; `sort -r` "three"; `ls -l` "-rwx------ 1 65534 65534 28 Dec  4 16:18 RAM:t1.txt"; `find /RAM -maxdepth 1 -name t1.txt -exec Developer:bin/wc -l "{}" "+"` "3 /RAM/t1.txt"; `xargs -a RAM:s.txt Developer:bin/echo` over `seq 1 300` gave "6  300" lines and words (the 480-byte limit); `date +%Y` "2026".
- AmigaShell drops a `+` at the end of a line (line continuation): find's `-exec ... {} +` needs it quoted.

## abc-shell (sh)

- Pipelines run one stage after another through temporary files (`-DUSE_TEMPFILES`, as upstream builds it): `yes | head -1` never ends.
- Each command runs in a new process (CreateNewProc of `execute_child`, then RunCommand). After a few dozen commands in all, a command faulted: "Error: 0x8100000E - Stack extends out of range", "Function Kernel_5_KrnSwitch", in uniq, sort and `/C/List`. A fresh guest ran a script of 20 `List` commands; the same script after 35 earlier commands faulted. 80 `List` commands in an AmigaShell script and 80 SystemTags calls from a C program, each run twice, did not fault. A larger CLI stack (`Stack 8400000`) did not help; neither did dropping the child's final Forbid() or waiting on a done flag.
- With commands run in sh's own process (as AmigaShell does), the fault went away but redirections failed with "too many files open in shell" after about 50 commands, and from then on in every new sh until a reboot: posixc's descriptor numbers come from the system-wide fd.library table.
- So sh is installed as a tool; the worker's shell stays AmigaShell.

## Worker and the tools

- Developer:bin was already in the default path, after C:, SYS:System and others. Names in both: cut date dir echo find install join sort touch who whoami; `find` ran SYS:System/Find, a window. Cut and Echo are shell built-ins.
- The worker's runner now has its own CLI (`NP_Cli`) and puts Developer:bin first in its path; the shell SystemTags starts copies it.
- Model run on QEMU (machine qemu5, model nvidia/minimaxai/minimax-m3.1-flash): `grep -n find a.txt` gave "2:find me here"; `sed s/one/ONE/ t1.txt` "ONE two"; `date +%Y` "2026" (GNU date); `diff a.txt t1.txt` exit 1 with "1,2c1,3"; `find . -name "*.txt"` gave "(no output)" (in AmigaShell `*` inside quotes is an escape); `ls | wc -l` failed with ": cannot access '|'" (AmigaShell has no `|`).

## Autostart

- `dist/aros/ocworker-autostart HOME=<folder>` (REMOVE turns it off) writes S:OpenCode-Run and S:OpenCode-Startup and appends three lines to S:User-Startup once (a second run does not add them again).
- Started straight from S:User-Startup with `Run <>NIL:`, the worker process ran but never came online and ignored Ctrl-C; with output in a file it printed nothing. Started 30 s later from a script it came online "45 s after reset".
- S:OpenCode-Run waits with `WaitForPort AROSTCP` (looping while it warns), then `Wait 10`, then runs `ocworker - - HOME=...`; S:OpenCode-Startup starts it with `Run <NIL: >T:ocworker.log Execute S:OpenCode-Run`. After a reboot the machine was online "40 s after reset" and T:ocworker.log held `link: welcomed as "qemu5" (reconnect)`.
- A running Execute holds S:OpenCode-Run open; the script then stops with "S:OpenCode-Run is in use; stop the worker first (Status, Break n)".
- SFS on the QEMU guest lost files written just before a `system_reset`: the worker read back as 65536 bytes and the autostart script as empty. Waiting 20 s before the reset kept them.
- The Dell's S:User-Startup was not changed.

## Gates

- `make aros` and `make aros-dell`: `PASS gates: 21 file(s), r12=0, libpthread absent`. `make test` exit 0.
