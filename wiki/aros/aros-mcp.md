# aros-mcp: MCP on AROS

> Sources: JJDSNT/aros-mcp, 2026-12-06; project work log, 2026-12-06
> Raw: [aros-mcp's OpenCode bridge tried on the QEMU lane](../../raw/aros/2026-12-06-aros-mcp-opencode-bridge-trial.md)
> Updated: 2026-12-06

## Overview

aros-mcp (JJDSNT, MIT) is an MCP server and client for AROS in C: `mcp.library`, a native endpoint `mcpserver`, and tools such as `list_volumes`. Its OpenCode example, `mcpattach`, lets the upstream OpenCode engine (v2.4.5) call selected AROS tools: AROS opens the engine's client-MCP WebSocket outbound, so nothing dials into AROS. The model sees the tools as `tools.<name>.<tool>` in Code Mode. It does not depend on OpenCode for AROS; it read 0.8.2 for the contract only.

## Behaviour (from its README)

- Up to four calls at once; a fifth is refused as busy (`-32003`).
- Unfinished calls are reported by outcome and effect: `-32001` not carried out, `-32002` interrupted (effect unknown, not retried), `-32004` carried out but the answer was lost.
- An engine cancel stops the native call; a lost connection cancels running calls and nothing is replayed; it reconnects with backoff from 0.5 s to 10 s.
- Plain WebSocket with Basic authentication: isolated networks only. No TLS, resources, prompts or progress.
- A direct mode lets the engine connect to `mcpserver` on AROS instead; that endpoint then listens on the network.

## Trial on the QEMU lane (2026-12-06)

- Built with this project's toolchain against the lane SDK; gates pass (r12=0, no libpthread, LoadSeg check).
- With an isolated v2.4.5 engine and a fake model, the engine attached (`mcp client attached server=aros tools=2`), called `list_volumes` and got the lane's volumes (`RAM Disk`, `AROS`) in 0.3 s.
- An engine interrupt after 2 s of a 10 s `test_sleep` stopped it on AROS (`cancelled by the engine`, 1990 ms, no answer sent).
- Not yet tried: the Zune window, the direct mode, the Dell, a real model.

## For this port

- The bridge works beside OpenCode for AROS rather than inside it: the app talks to the engine as a client; `mcpattach` gives the engine AROS tools. Both connect out to the same engine.
- Before use outside the lane: TLS or token authentication (the README plans a separate aros-websockets library), a Dell build against `build/sdk-dell`, and a way for the app to start it.

## See Also

- [AROS-contrib Components Relevant to the Port](aros-contrib-components.md)
- [Porting Strategy](../port/porting-strategy.md)
- [Risks and Open Questions](../port/risks-and-open-questions.md)
