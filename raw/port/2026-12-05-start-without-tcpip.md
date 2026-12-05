# Starting without a TCP/IP stack

> Source: project work log (this repository): ocore/src/oc_aros_tls.c, ocore/src/oc_sys.c, ocore/src/oc_net.c, tests/net/test_net.c, build/nostack-serial.log, build/vm aros-test run; AROS source build/aros-core (workbench/network/common/lib/net/autoinit.c, strerror.c)
> Collected: 2026-12-05
> Published: 2026-12-05

## Cause

- `workbench/network/common/lib/net/autoinit.c`: `struct Library *SocketBase = NULL;` and `_STI_200_openSockets()`, registered with `ADD2INIT(AROS_openSockets, 10)`. When `OpenLibrary` fails it shows an EasyRequest "Unable to open bsdsocket.library version 4 or later" with "Exit %s" and returns 20. Its comment: "These functions are linked in only if the program references the global symbol "SocketBase"."
- Link trace (`-Wl,-y,SocketBase`, `--why-extract`) of OCUpdate: `SocketBase` is referenced by OpenSSL (`libssl-lib-quic_reactor.o`, `libcrypto-lib-bio_sock.o`, `bss_sock.o`, `bss_conn.o` and others) and by net.lib's `strerror.o`; `libnet.a(autoinit.o)` was extracted for `SocketBase`. jansson's `load.o` pulled net.lib's `strerror`, and `libssl-lib-qlog.o` its `getpid`.
- curl does not use the global: on AROS it opens a base per task (`Curl_aros_SocketBase()` in `lib/amigaos.c`). With no stack that returns NULL and curl would call through it.
- Linked without `-lnet`, the only undefined symbol was `SocketBase`; `strerror` and `getpid` came from `libposixc.a`. `miami_autoinit.o` was not extracted.

## Change

- `oc_aros_tls.c` defines `SocketBase` and opens it with `ADD2INIT` (and the errno pointer through `SocketBaseTags`); when no stack runs it stays NULL and the program starts.
- `-lmiami -lnet` removed from `ALIBS` in the Makefile and `miami net` from the contrib recipe's libraries.
- `oc_net_up()` (oc_sys.h): AROS `Curl_aros_SocketBase() != NULL`, checked again each time; POSIX 1 unless `OC_TEST_NO_STACK` is set. Text `OC_NET_NO_STACK`: "no TCP/IP stack is running (start it in Prefs/Network)".
- Checked before each transfer: requests (reply `OC_NET_ECONNECT` with that text), the event stream (state error), `oc_pair`, OCUpdate's fetch, `oc_ws`, ocworker's link. `oc_task_wait` and `oc_task_wait_fd` wait for the wake signal or the time without `WaitSelect` when there is no stack.

## Results

- No binary in `build/aros` or `build/aros-dell` contains "Unable to open bsdsocket" or "Unable to open miami".
- Host: `PASS net: 24 checks, 0 failure(s)` (was 20; the new test: no stack -> ECONNECT with the text, stream error, pairing error, then a request works once `OC_TEST_NO_STACK` is unset). All other host tests pass; both gates `PASS gates: 23 file(s), r12=0, libpthread absent`.
- AROS built from the AROS tree (QEMU, boot ISO with no stack, test edits removed afterwards and the ISO rebuilt; throwaway server on 127.0.0.1:4199, stopped, password file deleted), the project's `build/aros` programs:
  - `OCUpdate: no TCP/IP stack is running (start it in Prefs/Network)`, `OCTEST ocupdate-nostack rc=20`
  - `OCTEST ocworker-nostack rc=2` (usage exit)
  - `FAIL desktop: not connected, 0 sessions, ...`, `OCTEST opencode-nostack rc=5`
  - after AROSTCP started (`[AROSTCP] net0 is now online.`): `server 2.4.4: in range`, `OCTEST ocupdate rc=0`; `PASS desktop: connected, 200 sessions, 14 projects, 2 agents, 61 models, ...`, `OCTEST opencode rc=0`
- QEMU lane (ABI v1 image): `PASS aros-test (qemu): 6/6 programs`.
- Not run: the Dell.
