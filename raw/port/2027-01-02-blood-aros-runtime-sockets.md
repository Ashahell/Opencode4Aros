# AROS runtime socket calls landed, 2027-01-02

In `~/Work/blood-aros` (branch `aros`, commit `b5eb7e3b4`): the AROS
runtime now serves `socket`/`connect`/`bind`/`listen`/`accept`/
`send`/`recv`/`shutdown`/`setsockopt`/`getsockopt`/`getsockname`/
`getpeername`/`poll` over bsdsocket.library, translating
Linux-shaped addresses to AROS `sockaddr_in` and `poll` to
`WaitSelect`. Design note `docs/designs/2027-01-02-aros-runtime-sockets.md`
(reviewer verdict FITS). Verified build-only there: `aros/build-rt.sh`
rc 0, `aros/tests/build.sh` rc 0 (7 programs, `aros_lint` 0 ERR,
including the new `sockets` test). Here: `blood/aros.sh
aros-x86_64-dell` PASS against the rebuilt `libblood_aros.a` (the
first build exposed a duplicate `SocketBase` symbol, fixed with a
weak definition). Nothing run on the Dell; socket behaviour needs a
TCP/IP stack.
