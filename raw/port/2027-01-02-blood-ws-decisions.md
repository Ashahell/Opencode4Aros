# oc_ws pump and send decisions wired, 2027-01-02

The WebSocket pump's buffer growth (`grow_cap`), frame handling
(`frame_step`: close/ping/pong/accumulate/deliver/too-large) and
`send_all` retry decision (`send_step`: retry/wait/done/timeout/
curl error) are decided in `blood/bw.blood` and wired into
`ocore/src/oc_ws.c` through `glue_ws.c` (`oc_ws_grow_cap`,
`oc_ws_frame_step`, `oc_ws_send_step`) under `OC_BLOOD`; the curl
calls and buffers stay in C. The C originals remain for the plain
build.

Verified: `blood test` 136 pass, `make BLOOD=1 test` and
`make test` pass, `blood/aros.sh aros-x86_64-dell` PASS (7
programs, `aros_lint` 0 ERR). Nothing was run on the Dell in this
pass. Next: `oc_net` decisions (pairing error text, stream flush
accounting), then the `app/oc_app.c` pump, `worker/ocworker.c`,
and the Zune GUI.
