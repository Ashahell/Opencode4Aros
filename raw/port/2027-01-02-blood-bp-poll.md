# Blood: oc_mproc POSIX poll/kill decisions wired

The POSIX `oc_mproc_poll` state step (exited/drained transitions and
changed flag, given drain()'s result and what waitpid reported) and
the `oc_mproc_kill` signal-name parse are now decided in
`blood/bp.blood` (`poll_step`, `kill_signal`, exported as
`bp_poll_step`/`bp_kill_signal`); the C maps the kill code to its
SIG* constants and keeps the syscalls. The AROS runner path is
untouched (it does not use these). UBSan caught a signed-shift
overflow in the glue's packed decode; it now decodes through
`uint64_t`.

Verification: `blood test` 133 pass (1 new `bp` test), `make BLOOD=1
test` and `make test` pass, `blood/aros.sh aros-x86_64-dell` PASS,
`aros_lint` 0 ERR. Nothing was run on the Dell in this pass.
