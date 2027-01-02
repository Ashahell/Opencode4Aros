# Blood on AROS has no general syscall surface

Assessed 2027-01-02 in `~/Work/blood-aros` (branch `aros`). The AROS
runtime gives Blood a narrow fd-only surface, not syscalls in
general:

- `aros/rt/core.c`: `blood_aros_read`/`write`/`close`/`dup2` forward
  to the C library on descriptors C already opened; `mmap`/`munmap`
  are emulated over malloc regions (no kernel mapping, no file
  mappings); pthread keys/self are single-task shims, `getpid`
  returns 1; futex wake works, a real wait aborts as a deadlock.
  "One task only. Blood's thread-locals are ordinary globals on this
  target."
- `aros/rt/unsupported.c`: everything else the standard library can
  make fails with ENOSYS (38) — `open`/`openat`, `stat`/`fstat`/
  `lstat`, `poll`/`select`/`epoll`, `socket`/`connect`/`send`/
  `recv`, `fork`/`waitpid`/`exec`, `pthread_create`,
  `clock_gettime`/`nanosleep`, `unlink`/`mkdir`/`rename`,
  `getaddrinfo`, `dlopen`. Fail-closed: an error, never a wrong
  answer.
- `std/sys/fs/stat.blood`: `stat_layout()` has Linux, WASI and
  Darwin/Windows branches only; no AROS `struct stat` layout.
  `std/sys/fs/` has no AROS backend at all. So runtime shims and
  `std.sys` must grow together: an AROS layout plus a target
  predicate, errno/`O_*` mapping, before `open`/`stat` can be used
  from Blood.

Consequences for the Opencode4Aros port:

- Blood is capped at pure decisions. Dispatch, ranges, kinds and
  state transitions move (`bm_plan`, `bp.poll_step`, `bw_url`); the
  syscall that performs them stays in C. That split is structural,
  not stylistic.
- No concurrency in Blood on AROS: one task, no threads, processes
  or signals. The app pump and worker stay cooperative C loops.
- Runtime work is build-verifiable only here (`aros/build-rt.sh`,
  `aros/tests/build.sh`); behavior needs the Dell.
- Even a full syscall surface would not make the app all Blood:
  `oc_net`/`oc_ws` run on libcurl, `oc_noise` on OpenSSL, the GUI
  on AROS DOS/BSdSocket. Those need FFI bindings. The realistic end
  state is Blood deciding, C performing.

Next step (handoff `.handoff/2027-01-02-blood-runtime-fs.md`): AROS
runtime file support — an AROS `struct stat` layout + `std.os`
predicate, then `blood_aros_open`/`stat`/`fstat`/... in
`aros/rt/core.c` — design note first, verify by build only.
