# aros-mcp's OpenCode bridge (mcpattach) tried on the QEMU lane

> Source: https://github.com/JJDSNT/aros-mcp (commit 07c6c96, 2026-12-06), examples/opencode/README.md; project work log (this session)
> Collected: 2026-12-06
> Published: 2026-12-06

## The example (README, quoted facts)

- "`mcpattach` puts explicitly selected tools of a native aros-mcp endpoint in front of an OpenCode engine. It opens the engine's client-MCP WebSocket outbound from AROS." "Nothing dials into AROS."
- Pinned engine v2.4.5; "OpenCode4Aros: v0.8.2 was read for the contract only. Nothing here changes it or depends on it."
- Up to four calls at once; a fifth gets JSON-RPC error `-32003` ("busy"). Outcome codes `-32001` (not carried out), `-32002` (interrupted, effect unknown, not retried), `-32004` (carried out, answer could not be handed over).
- Engine cancel (`notifications/cancelled`) cancels the native call (`McpCallCancel`); a lost connection cancels running calls, nothing is replayed; reconnect backoff 0.5 s to 10 s.
- Not done: TLS ("The WebSocket is plaintext"; the password travels as Basic authentication; "Use it on an isolated network only"); resources, prompts, progress, catalog notifications, tickets.
- A direct mode: the engine is the MCP client of `mcpserver ... LISTEN 0.0.0.0 PORT 8765`, added with `PUT /api/experimental/mcp/aros` or in `opencode.json` under `mcp`.
- Evidence in the README: `test_oca` 59 checks; host bridge 22 checks (ASan/UBSan and TSAN); hosted AROS bridge 13 checks, longest window gap 105 ms; direct mode 27 checks.
- Licence: MIT.

## Trial on the QEMU lane

- Cloned to `build/ext/aros-mcp`. Built `mcp.library`, `mcpserver` (`-DMCP_VIA_LIB`) and `mcpattach` with the project toolchain against `build/sdk` (script `build/ext/build-mcp.sh`, the same sources as aros-mcp's `tools/build-aros.sh`). The lane SDK lacks `dnssd/dnssd.h`; the Dell SDK's headers were used as a fallback include path. `libclang_rt.builtins` in place of `-lgcc`.
- Gates: `PASS gates: 3 file(s), r12=0, libpthread absent`; `aros_arch_gate.py`: `RESULT: PASS`. `mcp.library` is an ET_REL (`REL (Relocatable file)`), 198712 bytes; `mcpattach` 117032; `mcpserver` 34640.
- Engine: host `opencode` v2.4.5, isolated XDG folders, a throwaway password, provider `fake` from aros-mcp's `tests/opencode/fake_llm.py`, on 127.0.0.1:4099 inside the lane's network namespace (the guest reaches it as 10.0.3.2:4099).
- AROS: `mcp.library` copied to `LIBS:`; `mcpserver EXPOSE list_volumes test_sleep` and `mcpattach ENGINE 10.0.3.2 PORT 4099 TOOLS list_volumes,test_sleep NAME aros LOG RAM:mcp/attach.log NOGUI`, both started with ocspawn.
- Engine log: `mcp client attached server=aros tools=2`. The model's system prompt listed `aros (2 tools, none shown)`.
- `tools.aros.list_volumes({})` from Code Mode, 0.3 s: `{"volumes":[{"name":"RAM Disk","mounted":true},{"name":"AROS","mounted":true}]}`, tool status `completed`.
- `tools.aros.test_sleep({ ms: 10000 })` interrupted from the engine after 2 s: the session was idle after 2.3 s; on AROS `outcome cancelled, effect unknown, delivered 0, ms 1990, text "cancelled by the engine"`.
- `tools.aros.test_sleep({ ms: 1500 })`: `RESULT: slept`; on AROS `ms 2162`, delivered.
- Ctrl-C to mcpattach: `disconnected: closed here (close 0)`. Afterwards mcpserver was stopped and `LIBS:mcp.library` deleted from the lane image.
- Not tried: the Zune window, the direct mode, the Dell, a real model.
