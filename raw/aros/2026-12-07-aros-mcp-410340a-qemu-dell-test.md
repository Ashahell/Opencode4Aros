# aros-mcp 410340a tested on the QEMU lane and the Dell

> Source: https://github.com/JJDSNT/aros-mcp (commits 07c6c96..410340a, 31 commits, fetched 2026-12-07); CoolCat's update message to the owner; project work log (this session)
> Collected: 2026-12-07
> Published: 2026-12-07

## What CoolCat said changed (message to the owner, summarised)

- SDK-specific builds, with the ABI/layout named in the binaries (build ID stamp).
- DNS-SD optional at build time.
- Configurable runtime library.
- Headless operation (NOGUI).
- Bearer authentication over TLS for the direct MCP endpoint (mcptls.library, mbedTLS 3.6.7).
- Bridge pairing without the server password (PAIR, session token kept in TOKENFILE).
- Known limits named by CoolCat: SMP/Clang validation, m68k entropy.
- Asked: "Please lemme know what worked or not for you."

## Builds (project toolchain, clang wrapper)

- build/ext/build-mcp2.sh: mcp.library, mcpserver (MCP_VIA_LIB), mcpcall, mcpattach. mcpattach linked with OpenCode for AROS 1.0.0's oc_ws.c, oc_sys.c, oc_aros_tls.c and oc_aros_crash.c and the project's curl, ssl, crypto, z.
- build/ext/build-mcptls.sh: mcptls.library from the AROS tree's mbedtls-3.6.7 sources and port files.
- QEMU lane build: no DNS-SD, build ID x86_64-unknown-aros/task-spinlock/base-last. Dell build: with DNS-SD, task-nospinlock.
- Gates: r12=0, no libpthread; aros_arch_gate RESULT: PASS.
- Link failure first: `U oc_crash_task`. OpenCode for AROS 1.0.0's oc_sys.c needs oc_aros_crash.c; aros-mcp's examples/opencode4aros/Makefile file lists are 0.8.2's, so its build breaks against 1.0.0 until oc_aros_crash.c is added.

## QEMU lane (engine v2.4.5, fake model, 10.0.3.2:4099)

- `Version FILE FULL` shows the layout in the stamp.
- mcpserver with TOKENFILE, TLSCERT, TLSKEY, through mcp.library and mcptls.library in LIBS:.
- mcpattach `PAIR <code> TOKENFILE RAM:mcp/oc.tok NATIVECA <cert> NATIVETOKEN <tok> NOGUI LOG`: engine log "mcp client attached server=aros tools=1"; list_volumes through the fake model in 0.3 s, status completed (RAM Disk, AROS).
- Output: "paired; the session token is kept in TOKENFILE"; oc.tok 55 bytes, protection ---rw-d.
- Second run reusing the token file: connected and attached without pairing.
- Wrong NATIVETOKEN: stays at "listing the native tools" until SECONDS runs out, no refusal message; the endpoint counted "auth: bearer, refused 0". The README says "A refusal stops the bridge".
- Wrong NATIVECA: retried with backoff 500 ms to 8000 ms; the note "did not list its tools (tls)" does not give the certificate reason.
- Bad engine token: "not attached: HTTP 401, the engine refused the credentials (pair again, or check the password); not retried" (good), but the exit code is 0.
- mcpserver stats at stop: accepted 24, done 14, tls handshakes 14, failed 10; memory before 2076793072, after 2074628288.

## Dell (e6320, engine on the host 192.168.1.81:4199)

- Dell build in RAM:mcp with a temporary `Assign LIBS: RAM:mcp ADD`.
- Pairing, TLS and Bearer chain worked: list_volumes gave RAM Disk and Arostest in 0.3 s, completed.
- mcpserver at stop: "accepted 5 done 5 ... auth: bearer, refused 0; tls: handshakes 5, failed 0".

## Patches 0001-0003 (examples/opencode4aros/patches)

- Written for the OpenCode4Aros v0.8.2 source. They do not apply to 1.0.0 with git apply (context in app/aros/opencode.c moved), but apply to 0.8.2 (commit 068f1c3) and a three-way merge onto 1.0.0 gives no conflicts in app/aros/opencode.c, app/oc_app.c and app/oc_app.h. 0.8.2 to 1.0.0 changed only 17 lines in app/.
- The merged 1.0.0 app builds with the project toolchain (10845072 bytes) and passes aros_arch_gate.
- 0001: "AROS tools" section in the Status window; AROSTOOLS/K, AROSLOG/K. 0002: one "MCP servers" list (engine, DNS-SD, bridge); NODISCOVER/S, SERVERSLOG/K. 0003: add and remove servers on the engine (PUT/DELETE /api/experimental/mcp/{name}), list kept in ENV:OpenCode4Aros/mcp-servers and its ENVARC: copy; SERVERSCFG/K.
- Review notes: the new strings are English only (not in OpenCode.cd); in oc_app_mcp_add the token is cleared from the local buffer, but json_string copies it into the request body, which is freed without clearing.

## Not tested

- Direct mode (the engine dialing AROS), DNS-SD at run time, the patched app running, m68k, SMP.
