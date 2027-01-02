# The oc_conn policy wired into the AROS Blood build, and run on the Dell

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/aros.sh` now wires the `oc_conn` policy the same way the host `BLOOD=1`
build does: `glue_conn.o` in the link line, `ref.o` built with `-DOC_BLOOD`
so the C `oc_conn_*` functions leave `oc_sse.c`, and symbol checks that all
seven `oc_conn_*` are defined exactly once and all seven `be_conn_*` are
present. `sh blood/aros.sh aros-x86_64-dell` passes (7 programs, `aros_lint`
0 ERR, 49 OK).

Run on the Dell E6320 through the spike agent: `locktest` PASS (diff 183590
calls, 0 wrong; sse 1683 calls, 0 wrong; highest inside 1), Blood `oclive`
PASS (5 checks, ws 5/5) against a host `opencode serve` 2.7.0. `lh5test`
stays build-only on the Dell: it needs the host `lh5enc` encoder.
