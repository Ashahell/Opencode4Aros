# oc_net decisions wired, 2027-01-02

The finished-job error mapping (`reply_err`), the pairing error
choice (`pair_error`) and the stream flush accounting
(`flush_step`) are decided in the new `blood/bn.blood` and wired
into `ocore/src/oc_net.c` through `blood/glue_net.c` under
`OC_BLOOD`; the curl transport, tasks and locks stay in C. The
AROS build links the `-DOC_BLOOD` `oc_net.o` and `glue_net.o`
before `libocore.a`, as with `oc_mfs`.

Verified: `blood test` 139 pass, `make BLOOD=1 test` and
`make test` pass, `blood/aros.sh aros-x86_64-dell` PASS (7
programs, `aros_lint` 0 ERR). Nothing was run on the Dell in this
pass. Next: the `app/oc_app.c` pump, `worker/ocworker.c`, and the
Zune GUI.
