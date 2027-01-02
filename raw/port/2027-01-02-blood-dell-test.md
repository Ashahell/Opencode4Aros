# Blood build tested on the Dell, 2027-01-02

The Dell E6320 (192.168.1.60, agent e6320) was available:
the spike server (host port 9292) showed the agent idle and
responsive (`echo dell-ok` rc=0).

`blood/aros.sh aros-x86_64-dell` PASS, then:

- `locktest` (Blood diff + SSE under the counting lock) put
  to `RAM:locktest` and run: `diff 213228 calls (0 wrong, 0
  failed), sse 1443 calls (0 wrong, 0 failed), highest
  inside 1` — PASS.
- Blood `OpenCode` put to `RAM:OpenCodeBlood` and run with
  no arguments: it launched and stayed in its GUI event loop
  (the agent went `busy` on the exec and no crash or exit
  was reported). The exec blocks the spike agent until the
  server's 900s exec timeout, so follow-up jobs queue behind
  it; the GUI window itself is evidence of a successful
  Blood build launch on ABIv1.

Not tested on the Dell: connecting the Blood build to a
server, the worker, or the runtime file/socket calls (the
Dell has no TCP/IP stack in this pass).
