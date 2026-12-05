# bsdsocket.library and the TCP/IP Stack on AROS

> Sources: project work log, 2026-12-04; 2026-12-05
> Raw: [Starting without a TCP/IP stack](../../raw/port/2026-12-05-start-without-tcpip.md); [The contrib recipe built in an AROS tree](../../raw/port/2026-12-05-contrib-recipe-aros-build.md); [Phase 6 slice 1: updater](../../raw/port/2026-12-04-phase6-updater.md); [Phase 7 slice 3: reconnect storms and AROSTCP stress](../../raw/port/2026-12-05-phase7-storms-and-stress.md)
> Updated: 2026-12-05

## Overview

On AROS, sockets come from bsdsocket.library, which exists only while a TCP/IP stack (AROSTCP) runs. A boot ISO starts no stack. How a program gets its library base decides whether it can start at all without one.

## net.lib's autoinit

- AROS net.lib (`workbench/network/common/lib/net/autoinit.c`) defines `struct Library *SocketBase = NULL;` and opens it at program start (`_STI_200_openSockets`, registered with `ADD2INIT(AROS_openSockets, 10)`).
- When `OpenLibrary` fails it shows "Unable to open bsdsocket.library version 4 or later" with an "Exit" button and returns 20: the program never reaches `main`.
- It is linked only when the program references the global `SocketBase`. In OpenCode that reference came from OpenSSL's socket code (`bio_sock.o`, `bss_sock.o`, `bss_conn.o`, `quic_reactor.o` and others), not from our code. net.lib's `strerror` and `getpid` were also linked; without `-lnet` both come from `libposixc.a`.

## Per-task bases in curl

- AROS-contrib curl opens one base per task (`Curl_aros_SocketBase()` in `lib/amigaos.c`) and does not use the global. With no stack it returns NULL, and curl would call through it.
- A program that ends without `oc_aros_tls_task_exit()` leaves "unfreed signal 0x10000" (curl's base).

## What OpenCode does (2026-12-05)

- Defines `SocketBase` itself in `oc_aros_tls.c`, opened with `ADD2INIT` only when a stack runs; links neither `-lnet` nor `-lmiami`.
- `oc_net_up()` is checked before each transfer; without a stack the transfer fails with "no TCP/IP stack is running (start it in Prefs/Network)", and the network task waits without `WaitSelect`.
- Proven on AROS booted without a stack: OCUpdate exits 20 with that message, OpenCode starts and reports "not connected"; after AROSTCP started, `PASS desktop: connected, 200 sessions, ...`. On the Dell, 6/6 test programs and `OCUpdate CHECK` over HTTPS.

## How many sockets at once

- AROSTCP refuses new connects past about 54-60 open sockets in all, whatever the number of tasks: on the Dell 9 tasks x 6 connections pass and 10 x 6 fail; one task with 48 passes and with 64 fails. The error comes in tens of ms (`Could not connect to server`). The QEMU lane behaves the same, so it is the stack, not SLIRP.
- Each bsdsocket base has its own descriptor table of `FD_SETSIZE` (`amiga_api.c`), so the limit is not per task.
- OpenCode keeps at most 6 connections per network task (`CURLMOPT_MAX_TOTAL_CONNECTIONS`); more requests wait in curl's queue (2026-12-05).

## Starting AROSTCP by hand (test machines)

Copy the whole `SYS:System/Network/AROSTCP` folder (it loads `inet.prot`, `transport.prot` and other modules from `Libs` beside the program), write `db/interfaces` and `db/static-routes` (`DEFAULT GATEWAY 10.0.2.2` under QEMU SLIRP), and `Run >NIL:` it; `Run >DEBUG:` gave "Run: filesystem action type unknown".

## See Also

- [Packaging a Program for AROS Contrib](contrib-packaging.md)
- [Phase 6 Updater and Release Pipeline](../port/phase6-updater.md)
- [Phase 2 Core](../port/phase2-core.md)
