# aros-mcp f5a7252: the fixes for the 410340a findings, retested on the QEMU lane

> Source: https://github.com/JJDSNT/aros-mcp (commit f5a7252, AI_context/issues/ISSUE-0029.md); CoolCat's message to the owner, 2026-12-07; project work log (this session)
> Collected: 2026-12-08
> Published: 2026-12-07

## CoolCat's message (summarised)

- All reported issues addressed, on main at f5a7252.
- The bridge reports invalid native tokens at once, stops on certificate verification failures with a diagnostic, and returns non-zero exit codes on terminal failures.
- Credential handling improved; the integration moved to OpenCode4Aros 1.0.0 with five patches and localization.
- Their benches: hosted fault tests 12/12; the patched 1.0.0 app 18/18 with the German catalog.
- Two points left for the owner:
  - "The serialized request body in oc_net.c may retain a copy of the Bearer token until its buffer is freed."
  - "The catalog names deutsch and nederlands may not match the AROS Locale names german and dutch."

## ISSUE-0029 (their record, facts)

- Cause of the hang: the test token did not have the form McpCallCreate accepts (16 to 256 characters of `A-Za-z0-9-._~+/`, `=` only at the end), so it was refused in the library and never reached mcpserver ("refused 0").
- mcpattach returns RETURN_ERROR (10) when the bridge stopped for good, RETURN_FAIL (20) when it cannot start, 0 for an ordinary end; the exit is logged as `{"ev":"exit","stop":N,"rc":10}`.
- Token buffers wiped with volatile stores; token files read unbuffered (`setvbuf(_IONBF)`).
- Pins `OpenCode-1.0.0-src.tar.gz`; `oc_aros_crash.c` added to PORTA and POCORE.
- Patch 0005 adds the strings of 0001 to 0004 to OpenCode.cd as ids 141 to 170, German and Dutch; "the German and Dutch entries were written here, not by native speakers".

## Retest on the QEMU lane (2026-12-08)

- Built at f5a7252 with build-mcp2.sh (no DNS-SD) and build-mcptls.sh; `ci/aros-gates.sh`: PASS, 5 files, r12=0, libpthread absent; aros_arch_gate RESULT: PASS. One compiler warning: `src/net/mcp_call.c:162:16: warning: variable 'node' is used uninitialized whenever '?:' condition is false`.
- Engine: the lane's own opencode v2.4.5 on 10.0.2.2:4096; pairing code from `POST /api/pair`. mcpserver with TLS and TOKENFILE on 127.0.0.1:8443, a PLAIN one on 8444. Test files only in RAM:ft with `Assign LIBS: RAM:ft ADD`.
- Results (exit code, last note):
  - a, pairing, SECONDS 15: rc 0; "paired; the session token is kept in TOKENFILE"; attached. The shell printed "returned with unfreed signal 0x10000".
  - b, short native token: rc 10; "no native call can be made: invalid token: 16 to 256 characters of letters, digits, -._~+/ (and = at the end)"; "not retried".
  - c, well-formed wrong native token: rc 10; "the native endpoint refused its token (HTTP 401); not retried".
  - d, wrong NATIVECA: rc 10; "tls: TLS: the certificate is not from a trusted authority; the certificate failed verification"; "check NATIVECA and NATIVENAME; not retried".
  - e, bad engine session token: rc 10; "not attached: HTTP 401, the engine refused the credentials (pair again, or check the password); not retried".
  - f, TLS against a plaintext endpoint, SECONDS 15: rc 0; "the handshake failed before the certificate (not a TLS server, or nothing in common)"; "retrying in 8000 ms".
- The whole script took 39157 ms, of which cases a and f were 15 s each.
- mcpserver at stop: "auth: bearer, refused 1"; "tls: handshakes 7, failed 1".
- No token, wrong token or pairing code found in any log or output fetched from the lane.

## Patches against our 1.0.0

- All five (0001 to 0005) apply with `patch -p1` to this project's 1.0.0 source.
- The patched app (with oca_multi, oca_mfront, mcp_hub, mcp_hub_lib) builds with the project toolchain, 12656832 bytes, no warnings; gates PASS.
- `tools/catcomp.py check` passes for deutsch.ct and nederlands.ct.

## The two open points, checked in this project

- Catalog names: AROS's languages are `german.language` and `dutch.language` (Locale/Languages), and its own catalogs live in `Locale/Catalogs/german`, `Locale/Catalogs/dutch`. This project ships `Catalogs/deutsch` and `Catalogs/nederlands` (and `## language deutsch` in deutsch.ct); `open_catalog` passes `OC_Language` only when a language is given, so with Locale prefs set to German the catalog is not found. The earlier German test passed the language explicitly. CoolCat is right.
- oc_net.c: `json_dumps` makes the body (line 145), the job copies it (`malloc`/`memcpy`, lines 95-97), and both are freed without wiping (lines 330, 528). Only patch 0003 sends a credential in a body.
