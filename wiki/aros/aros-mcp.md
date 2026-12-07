# aros-mcp: MCP on AROS

> Sources: JJDSNT/aros-mcp, 2026-12-06; JJDSNT/aros-mcp 410340a and CoolCat's update message, 2026-12-07; project work log, 2026-12-06 and 2026-12-07
> Raw: [aros-mcp's OpenCode bridge tried on the QEMU lane](../../raw/aros/2026-12-06-aros-mcp-opencode-bridge-trial.md); [aros-mcp 410340a tested on the QEMU lane and the Dell](../../raw/aros/2026-12-07-aros-mcp-410340a-qemu-dell-test.md)
> Updated: 2026-12-07

## Overview

aros-mcp (JJDSNT, MIT) is an MCP server and client for AROS in C: `mcp.library`, a native endpoint `mcpserver`, and tools such as `list_volumes`. Its OpenCode example, `mcpattach`, lets the upstream OpenCode engine (v2.4.5) call selected AROS tools: AROS opens the engine's client-MCP WebSocket outbound, so nothing dials into AROS. The model sees the tools as `tools.<name>.<tool>` in Code Mode. It does not depend on OpenCode for AROS; it read 0.8.2 for the contract only.

## Behaviour (from its README)

- Up to four calls at once; a fifth is refused as busy (`-32003`).
- Unfinished calls are reported by outcome and effect: `-32001` not carried out, `-32002` interrupted (effect unknown, not retried), `-32004` carried out but the answer was lost.
- An engine cancel stops the native call; a lost connection cancels running calls and nothing is replayed; it reconnects with backoff from 0.5 s to 10 s.
- Plain WebSocket with Basic authentication: isolated networks only. No TLS, resources, prompts or progress.

> **Status: Outdated** (2026-12-07)
> Since 410340a the bridge pairs with the engine (`PAIR`, session token kept in `TOKENFILE`) instead of using the server password, and the native endpoint can require TLS and a Bearer token (`mcptls.library`, mbedTLS 3.6.7; `NATIVECA`, `NATIVETOKEN`). See below.
- A direct mode lets the engine connect to `mcpserver` on AROS instead; that endpoint then listens on the network.

## Trial on the QEMU lane (2026-12-06)

- Built with this project's toolchain against the lane SDK; gates pass (r12=0, no libpthread, LoadSeg check).
- With an isolated v2.4.5 engine and a fake model, the engine attached (`mcp client attached server=aros tools=2`), called `list_volumes` and got the lane's volumes (`RAM Disk`, `AROS`) in 0.3 s.
- An engine interrupt after 2 s of a 10 s `test_sleep` stopped it on AROS (`cancelled by the engine`, 1990 ms, no answer sent).
- Not yet tried: the Zune window, the direct mode, the Dell, a real model.

## Update 410340a tested (2026-12-07)

CoolCat listed: SDK-specific builds with the ABI named in the binaries, optional DNS-SD, a configurable runtime library, headless operation (`NOGUI`), Bearer over TLS for the direct endpoint, and pairing without the server password; known limits SMP/Clang validation and m68k entropy.

| Test | QEMU lane | Dell |
|---|---|---|
| Build stamp (`Version FILE FULL`) | `x86_64-unknown-aros/task-spinlock/base-last`, no DNS-SD | `task-nospinlock`, with DNS-SD |
| Pairing, then token reuse | paired; token file 55 bytes, `---rw-d`; reused without pairing | paired |
| TLS + Bearer native endpoint, `NOGUI` | `list_volumes` in 0.3 s, completed | `list_volumes` in 0.3 s (RAM Disk, Arostest); 5 accepted, 5 done, 0 TLS failures |

- Builds: `build/ext/build-mcp2.sh` and `build/ext/build-mcptls.sh` (local, not in git) with the project toolchain; gates pass.
- Problems found:
  - A wrong `NATIVETOKEN` hangs at "listing the native tools" until `SECONDS` runs out, with no refusal; the README says "A refusal stops the bridge".
  - A wrong `NATIVECA` is retried with backoff 500 ms to 8000 ms, and the note does not name the certificate reason.
  - An engine 401 is reported well and not retried, but the exit code is 0.
  - `mcpattach` against OpenCode for AROS 1.0.0 fails to link (`U oc_crash_task`) until `oc_aros_crash.c` is added; aros-mcp's file lists are 0.8.2's.
- Patches 0001–0003 (Status-window AROS tools, one MCP servers list, servers managed on the engine) target 0.8.2. They merge onto 1.0.0 without conflicts and the merged app builds and passes the arch gate; not run yet. Their new strings are English only, and 0003 keeps its list in `ENVARC:`.
- Not tested: direct mode, DNS-SD at run time, the patched app running, m68k, SMP.

## For this port

- The bridge works beside OpenCode for AROS rather than inside it: the app talks to the engine as a client; `mcpattach` gives the engine AROS tools. Both connect out to the same engine.
- Before use outside the lane: TLS or token authentication (the README plans a separate aros-websockets library), a Dell build against `build/sdk-dell`, and a way for the app to start it. Since 2026-12-07 the first two are done and work on the Dell; starting it from the app is what patch 0001 offers.

## See Also

- [AROS-contrib Components Relevant to the Port](aros-contrib-components.md)
- [Porting Strategy](../port/porting-strategy.md)
- [Risks and Open Questions](../port/risks-and-open-questions.md)
