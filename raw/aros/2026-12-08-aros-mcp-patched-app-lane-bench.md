# CoolCat's patched OpenCode app (patches 0001-0005) run on the QEMU lane

> Source: project work log (this session); JJDSNT/aros-mcp f5a7252 (tests/aros/ocapp100.script, tests/opencode/app_bridge_check.py, tests/opencode/run_aros_host.sh, AI_context/issues/ISSUE-0029.md)
> Collected: 2026-12-08
> Published: 2026-12-08

## Build

- Script `build/ext/build-ocapp.sh` (local, git-ignored): `git archive HEAD` (4d3fcff, with `german.ct`/`dutch.ct` and the oc_net wipes) into `build/ext/ocapp-src`, then patches 0001 to 0005 from aros-mcp f5a7252 with `patch -p1`. Patch 0005 was retargeted with sed: `catalogs/deutsch.ct` -> `catalogs/german.ct`, `catalogs/nederlands.ct` -> `catalogs/dutch.ct`. All hunks applied (some with an offset of 1 line).
- Compiled with the project toolchain (`ci/aros-env.sh`, QEMU lane SDK) and the file lists of aros-mcp's `examples/opencode4aros/Makefile` (port-aros): `OpenCode` 12658448 bytes, no warnings. Catalogs `Catalogs/german` and `Catalogs/dutch` from `tools/catcomp.py`.
- `ci/aros-gates.sh`: PASS, r12=0, libpthread absent. aros_arch_gate: PASS, relocs 192627.

## Bench (adapted O8(b), CoolCat's ocapp100)

- Guest: `RAM:oc/bench.script`, a copy of ocapp100.script with these changes: no ARDA (the `arda` server is a plaintext `mcpserver` named `plain` on 127.0.0.1:8780 exposing list_volumes); German Locale prefs copied to `ENV:Sys/locale.prefs` and no `LANG`; engine at `10.0.2.2:4098`; everything in RAM: and ENV:.
- Servers: `plain` (plaintext, 8780), `aros` (TLS + Bearer, 8443, BRIDGECA), `wrong` (same endpoint, wrong token), `late` (8792, started when the checker asks), as in o8b-mcp-servers.cfg.
- Host, inside the lane's network namespace: a second opencode v2.4.5 on 0.0.0.0:4098 with a fake model (aros-mcp's fake_llm on 127.0.0.1:18100) and the bench's lab password; `lane_bridge_check.py` = app_bridge_check.py with arda renamed plain, its tool call `tools.plain.list_volumes`, and the call check reduced to "ram disk" appearing at least three times. Guest files mirrored with the spool's `--get`.

## Result

- `18 passed, 0 failed`.
- plain and aros attached; wrong: "the server refused its token (HTTP 401); not retried", never attached; late waited ("unreachable (nothing sent)"), then attached once its server came.
- The engine offered `aros`, `late` and `plain` ("1 tool, none shown"), not `wrong`.
- Bridge calls: `BRIDGECALL plain list_volumes: ok (done)`, `BRIDGECALL aros list_volumes: ok (done)`, `BRIDGECALL late list_volumes: ok (done)`; then `REMOVE late`, `BRIDGEREMOVED late`.
- Rows at the end: plain and aros `Bridge | Bridge | Connected`, wrong `Bridge | Bridge | Error`, late gone.
- After the engine's restart: "closed by the engine; again in 500 ms", then plain and aros attached again; wrong not retried, late not back, nothing re-applied.
- App summary: `server 2.4.5 in range, lang deutsch: _Neue Sitzung`, `rc 0`. `BRIDGEEND - answered 5`. `SERVERS_END rebuilds 23 redraws 7 longest_ticks 0`.
- MEM: `start avail 2056615408 attachment 130472 hub 13512`; `plain avail 2053449696 used 3165712`; `late avail 2050999152 used 5616256`.
- No token and no password in anything written on AROS.

## Observation: late in the engine's session

- The engine's tool part for the turn reads "Error: Unknown tool 'late.list_volumes'. Did you mean tools.aros.list_volumes?", while the bridge logged `BRIDGECALL late list_volumes: ok (done)`.
- The fake model's third request carried "<system-update>\nThe Code Mode tool catalog has changed." and its fourth the Unknown tool error: late attached during the turn. An engine-side effect of the catalog changing mid-turn, not the app's. The original check (`"ram"` and `"arda"` in the parts) would pass on this text too, since the tool names are in its metadata.

## Lane trouble on the way (not the app)

- Twice, right after the bench script started on a fresh boot, a `Software Failure` in `sfs-handler` (Task DH0, `0x80000003 - Illegal address access`, PC 0x1D7A250, Function `mainloop` offset 0x2D50); the agent stopped answering. Same signature as the 2026-12-06 git note.
- On the next boot, mcpservers started with `Run` from a separate exec said "mcpserver: no mcp.library", and one started in the foreground hung. Lookups of `mcp.library` in AROS:Libs, AROS:Devs/Drivers and AROS:Classes answered "object not found" at once; `Info` showed DH0 with 0 errors.
- On the boot after that, a warm-up script (`Assign LIBS: RAM:oc ADD`, one TLS mcpserver with `Run`, `Break` it) loaded both libraries, and the bench ran. Not explained.
- The spool's exec output is cut at about 8 KB (a dump returned 7927 bytes and ended mid-line); files are fetched with `--get` instead.
- `mcpserver`'s `RUNMS` is not a run time: servers started with `RUNMS 5000` were still running and held their ports until a `Break`.
