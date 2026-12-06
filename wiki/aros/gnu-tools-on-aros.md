# GNU Tools on AROS

> Sources: project work log, 2026-12-04
> Raw: [Phase 5 rest: identity, GNU tools and autostart](../../raw/port/2026-12-04-phase5-gnu-tools-autostart.md); [Git cross-build and tests](../../raw/aros/2026-12-06-git-cross-build-and-tests.md)
> Updated: 2026-12-06

## Overview

coreutils 9.11, grep 3.12, sed 4.10, diffutils 3.12, patch 2.8, findutils 4.11.0 and abc-shell (`sh`) are cross-built for AROS x86_64. They use the native toolchain's cross gcc, the GNU sources and the AROS diffs from aros-development-team/contrib. One build exists per struct layout: `build/sdk` (QEMU lane) and `build/sdk-dell` (the Dell). Each build has 112 programs, installed in `SYS:Developer/bin`. The machine worker puts that folder first in the path of the commands it runs.

## Build and install

- Build with `ci/gnutools-build.sh [SDK] [PKG...]`. The output is `build/gnutools/out-<sdk>/bin` and a ustar tar, `build/gnutools/gnu-<sdk>.tar`.
- Install with `ocfetch -x IP PORT /gnu-<sdk>.tar SYS:`.
- Linking with `-nix` lets the tools take POSIX paths (`/RAM/x`) as well as AROS paths (`RAM:x`).
- Two shims are linked in:
  - `ci/nativegcc-pthread.c` gives pthread, getrusage and an 8 MB stack.
  - `ci/gnutools-shim.c` gives printf size letters, getrandom, no requesters and a SystemTags spawn.
- `ci/patches/findutils-4.11.0-oc-spawn.diff` makes xargs and `find -exec` run their commands with SystemTags.

## AROS gaps and fixes

| Symptom | Cause | Fix |
|---|---|---|
| diff -u printed "@@ -%td,%td +%td,%td @@" | printf lacks `t`, `j`, `hh` | `--wrap` the printf family (and the `__posixc_` names) to rewrite the format |
| `diff -u` crashed in `__strftime_internal` | localtime leaves tm_zone NULL | `ac_cv_member_struct_tm_tm_zone=no` |
| ls showed no month | nl_langinfo has no month or day names | `ac_cv_func_nl_langinfo=no ac_cv_header_langinfo_h=no` |
| wc: "Stack extends out of range" | startup.o has no `__stack` variable; programs get the caller's stack (200000 bytes from the spike agent) | a program entry swaps to an 8 MB stack |
| patch stopped at an "insert volume "dev"" requester | gnulib's getrandom reads /dev/urandom, which becomes volume `dev:` | getrandom in the shim |
| sort: "close failed: t1.txt: Bad file number" | gnulib replaced fclose when cross-building | `gl_cv_func_fflush_stdin=yes gl_cv_func_fclose_stdin=yes` |
| xargs stopped at "insert volume "proc"", then hung | requesters for POSIX paths; vfork and a close-on-exec pipe | requesters off per tool; SystemTags instead of vfork, lines up to 480 bytes (E2BIG makes xargs pass fewer arguments) |

These tools still use vfork, which faults on the Dell's SMP kernel: timeout, `split --filter`, `sort --compress-program` and `install -s`. git's run_command uses vfork too (contrib patch: `#define fork vfork`), so clone and fetch fail on both machines; see [Git cross-build and tests](../../raw/aros/2026-12-06-git-cross-build-and-tests.md).

## Using them from AmigaShell

- AmigaShell has no `|` pipes.
- Inside quotes, `*` is an escape character, so `find . -name "*.txt"` finds nothing.
- A `+` at the end of a line means the line continues, so write `-exec cmd "{}" "+"`.
- Some names exist both as GNU tools and as AROS commands: cut, date, dir, echo, find, install, join, sort, touch, who and whoami.
  - Cut and Echo are shell built-ins, so the AROS versions always win.
  - With Developer:bin last in the default path, `find` ran SYS:System/Find, which opens a window.

## abc-shell

- Pipelines run one stage after another through temporary files, so `yes | head -1` never ends.
- **Known fault.** Each command runs in a new process. After a few dozen commands in all (counted across sh runs), a command faulted with "Stack extends out of range" in KrnSwitch, even `/C/List`. The fault stays until the machine reboots.
  - AmigaShell scripts and SystemTags loops of 80 commands, each run twice, did not fault.
  - Running commands inside sh's own process stopped the fault. Instead, redirections failed with "too many files open in shell" until a reboot: the C library's descriptor numbers come from the system-wide fd.library table.
- So sh is installed as a tool, and the worker's shell stays AmigaShell.

## See Also

- [Native gcc Toolchain on AROS](native-gcc-toolchain.md)
- [Phase 5 Machine Worker](../port/phase5-worker.md)
- [AROS-contrib Components](aros-contrib-components.md)
