# The oc_conn policy wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

Wiring `blood/be.blood`'s connection policy into the app build: `be_conn_init`, `be_conn_poll`, `be_conn_opened`, `be_conn_activity`, `be_conn_connected`, `be_conn_closed` and `be_conn_deadline` exports over the `oc_conn` struct's bytes in its x86-64 layout (sizeof 216, `error` at 84), `blood/glue_conn.c` presenting the seven C functions, and the C left out under `OC_BLOOD`. The batch/merge half stays in `bj.Doc`; the network task stays in C.

Verification: `cd blood && blood test be` passes (3 tests); `make BLOOD=1 test` and `make test` both pass. Committed on branch `blood` as `9891c25`.
