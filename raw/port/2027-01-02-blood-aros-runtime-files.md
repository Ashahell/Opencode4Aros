# AROS runtime file calls landed, 2027-01-02

In `~/Work/blood-aros` (branch `aros`, commit `460db8436`): the AROS
runtime now serves `open`/`openat`/`stat`/`fstat`/`lstat`/`fstatat`/
`mkdir`/`rmdir`/`unlink`/`unlinkat`/`rename`/`chdir`/`getcwd`/
`lseek`/`pread`/`fcntl`/`fsync`/`ftruncate`/`readlink`/`link`/
`fchmod` over posixc, translating Linux flag values and repacking
`struct stat` into the Linux x86-64 word layout `std.sys` decodes.
`pwrite`, `fdatasync`, `readlinkat`, `linkat`, `faccessat` and
`symlinkat` stay `ENOSYS` (not served by posixc); `O_NOFOLLOW` is
refused with `ENOSYS` rather than silently followed. Design note
`docs/designs/2027-01-02-aros-runtime-files.md`; reviewer objections
answered in code.

Verified build-only there: `aros/build-rt.sh` rc 0, `aros/tests/build.sh`
rc 0 (6 programs, `aros_lint` 0 ERR, including the new `files` test).
Here: `blood test` 133 pass, `blood/aros.sh aros-x86_64-dell` PASS
against the rebuilt `libblood_aros.a`. Nothing run on the Dell.
