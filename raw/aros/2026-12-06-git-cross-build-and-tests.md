# Git 2.55.0 cross-built for AROS and tried on QEMU and the Dell

> Source: project work log (this session)
> Collected: 2026-12-06
> Published: 2026-12-06

## Build

- Source: `https://github.com/git/git/archive/v2.55.0.tar.gz` (12209821 bytes, sha256 72923418db7b26dfddc21e2268660c5118e560bdfaa09b4489b67b38e9b69c49), saved as `build/aros-ports/git/v2.55.0.tar.gz`; contrib's `v2.55.0-aros.diff` applied with `patch -f -p1`.
- Built outside the AROS tree with the project toolchain (`ci/x86_64-aros-cc`, clang) and git's own Makefile, `uname_S=AROS` so the patch's AROS section of `config.mak.uname` applies; script `build/git-aros/build.sh` (not committed). `AROS_SDKROOT` picks the layout: `build/sdk` for the QEMU lane, `build/sdk-dell` for the Dell.
- Extra make settings, each for a missing piece in the SDK:
  - `NO_MEMMEM`, `NO_MKDTEMP` (`/* NOTIMPL char *mkdtemp(char *); */` in posixc `stdlib.h`), `NO_SETITIMER`, `NO_IPV6` (no `getaddrinfo`), `NO_HSTRERROR`;
  - `NO_PTHREADS`, `NO_ICONV`, `NO_EXPAT`, `NO_PERL`, `NO_TCLTK`, `NO_RUST`;
  - curl, openssl and jansson from `build/deps/aros`, zlib and zstd from the SDK.
- collect-aros adds a hard-coded `libpthread.a` from the Vulkan4Aros tree when a pthread symbol is left undefined (`[collect-aros] undefined pthread symbol '%s' (emulated-TLS dependency); adding %s`). curl's `amigaos.o` and `curl_share.o` need `pthread_once`, `pthread_key_create`, `pthread_mutex_*` and `pthread_testcancel`; linking ocore's `oc_aros_tls.c` (built with `-DSocketBase=oc_tls_SocketBase`, since git's patched `common-main.c` defines its own `SocketBase`) supplies them.
- Linked with the SDK's `nixmain.o`, like contrib's `nix=yes`: without it `getcwd()` returns `RAM Disk:git/w/local` and git fails with `chmod on RAM Disk:git/w/local/RAM Disk:git/w/local/.git/config.lock failed`.
- Gates on both builds: `PASS gates: ... r12=0, libpthread absent`; Vulkan4Aros `aros_arch_gate.py`: `RESULT: PASS`.

## Changes beyond the contrib patch (`build/git-aros/aros-extra.diff`)

- The null device: AROS has no `/dev/null` (`fatal: could not open '/dev/null' for reading and writing`); `GIT_DEVNULL` is `NIL:` on AROS, used where git opens it (`setup.c`, `run-command.c`, `csum-file.c`, `daemon.c`, `builtin/credential-cache--daemon.c`, `builtin/merge-file.c`).
- `common-main.c`: `pr_WindowPtr = -1`. Repository discovery walks up to `/`, whose entries are volumes, and probed `.git`; AROS put up "Please insert volume ".git" in any drive" and the agent blocked.
- `common-main.c`: the contrib patch ran `cmd_main()` only when `bsdsocket.library` opened; now it always runs.
- `run-command.c`: `fork` is `vfork` on AROS (contrib patch), so the child's `set_die_routine(child_die_fn)` also changed the parent's; every later error in git printed `die() should not be called in child`. The parent's routines are put back after the fork (`get_die_routine()` added to `usage.c`).

## Results

- QEMU lane (posixc.library 0.40 (09/23/26), stdc.library 0.49):
  - `git version 2.55.0`.
  - Local repository: init, add, commit, diff, log, branch, switch and fsck work (with `safe.directory=*`, a copy of git in the exec folder, `GIT_PAGER=cat`).
  - Without `safe.directory`: `fatal: detected dubious ownership in repository at '/RAM Disk/git/w/local'`.
  - Without git in `GIT_EXEC_PATH`: `error: cannot run maintenance: No such file or directory` (git runs itself as a helper).
  - Clone over HTTP from the host (dumb HTTP server in the lane's network): `fatal: can't dup helper output fd: Bad file number`. After the vfork child closes its pipe ends, the parent's are closed too.
  - One run hit `Software Failure` in `sfs-handler` (DH0, `0x80000003 - Illegal address access`, Function `mainloop`) during a `Copy` inside RAM:, after two lane restarts.
- Dell (posixc.library 0.42 (11/24/26), stdc.library 0.53), Dell build, all in RAM::
  - `git version 2.55.0`; init, add, commit (`[main (root-commit) 814d5be] first`), diff, log, switch, branch work.
  - `git fsck` hung: Status showed `RAM:git/git` and a `vfork()` process; `Break C` to both did not end them; they stay until a reboot.
  - Clone over HTTPS not tried after that: it uses the same run_command/vfork path.
- Every git run prints `returned with unfreed signal 0x10000`.
- The AROS source tree in `build/aros-core` (commit f4ce436d) has a posixc `__vfork.c` that gives the pretend-child its own descriptor table (`PosixCBase->fd_owner = udata->child_posixcbase`), with a comment naming git's sideband-demux thread; posixc there is version 0.46.
