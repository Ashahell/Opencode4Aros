# ocworker decisions wired, 2027-01-02

The worker's pure decisions are now in the new `blood/bk.blood` and
wired into `worker/ocworker.c` through `blood/glue_worker.c` under
`OC_BLOOD`: base64url padding/trim, the receive wait quantum and
timeout, the frame step (close/ping/pong/accumulate/complete/full),
the message dispatch, and the process exit/busy rules. The
WebSocket transport, processes and Noise handshake stay in C. The
AROS ocworker build is plain (no `OC_BLOOD`), so the C originals
remain there.

Verified: `blood test` 144 pass, `make BLOOD=1 test` (including
the Blood `ocworker` link) and `make test` pass,
`blood/aros.sh aros-x86_64-dell` PASS (7 programs, `aros_lint` 0
ERR). Nothing was run on the Dell in this pass. Next: the Zune GUI
(`app/aros/*`).
