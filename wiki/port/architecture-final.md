# OpenCode for AROS — Architecture (final)

> Sources: project work log, 2026-12-09; terminills aros-web/chromium-aros-patches READMEs, 2026-12-09
> Raw: [architecture decision record](../../raw/port/2026-12-09-architecture-decision.md); [E1 inputs and findings](../../raw/port/2026-12-09-e1-inputs.md)
> Updated: 2026-12-09

## Overview

OpenCode for AROS is a **native AROS x86_64 desktop client** (all C, Zune/MUI) that connects to a host
running `opencode serve`. A companion **machine worker** (`ocworker`) lets the host's AI agent read,
write, build, and run programs directly on the AROS machine. The engine itself (`opencode serve`,
TypeScript/Node) stays on the host. Nothing on AROS requires Chromium, V8, Node, Bun, or a JIT.

The Chromium/Node path (plan phases E1–E6, "run the OpenCode engine on AROS itself") was explored
and **not pursued**: licensing on `aros-web`/`chromium-aros-patches` is unresolved, the Chromium
checkout is tens of GB, Node integration with the Chromium 156 engine is unvalidated, and memory
concerns exist on AROS hardware. The all-C client already delivers the full desktop experience.

## Architecture

```
AROS (all C, native)                          Host: Linux/macOS VM, LAN box, or cloud
┌─────────────────────────────────────────┐   ┌─────────────────────────────────┐
│ OpenCode desktop (Zune/MUI)             │ HTTP  │ opencode serve --service    │
│   ocore-c: oc_api, oc_events,           │ +TLS  │  @opencode/server (2.x)     │
│   oc_net, oc_sse, oc_ws, oc_store       │ SSE   │  /api/*  (openapi.json)     │
│   oc_local, oc_md                       │ WS    │  /api/event                 │
│                                         │       │  /api/experimental/...      │
│ OpenCode-Machine (C): ocworker          │─Noise─┼─► machine link (fs/proc)    │
│   oc_ws + oc_noise (XX, AES-GCM)        │ over  │                             │
└─────────────────────────────────────────┘   WS   └─────────────────────────────┘
```

| Component | Language | Depends on |
|-----------|----------|------------|
| `ocore-c` (static lib `libocore.a`) | C99 | curl, openssl, jansson, codesets |
| OpenCode desktop | C + Zune | ocore-c, muimaster, texteditor/nlist/listtree/betterstring/busy/calltips/qrcode, application.library, locale |
| OpenCode-Machine worker (`ocworker`) | C | ocore-c (`oc_ws`, `oc_noise`), dos, exec |
| OpenCode-Update (`OCUpdate`) | C | ocore-c (`oc_net`), lha/unarc |
| `opencode serve` (host) | TypeScript/Node | upstream OpenCode 2.x |

## What runs where

| Responsibility | Runs on |
|----------------|---------|
| Chat UI, transcript, sessions, projects | AROS desktop (C, Zune) |
| Streaming chat, tool calls, permissions | AROS desktop → host server |
| Model inference (Anthropic, OpenAI, Nvidia, …) | host server |
| File read/write on AROS volumes | AROS `ocworker` (host agent reaches via machine link) |
| Running AROS commands (gcc, make, shell) | AROS `ocworker` |
| MCP servers (AROS tools, e.g. `list_volumes`) | host bridges to AROS `mcpserver` |
| Self-update (signed feed, Ed25519) | AROS `OCUpdate` + desktop |

## Key capabilities (verified on QEMU + Dell E6320)

- **ARexx port** `OPENCODE.1`: `PROMPT`, `NEWSESSION`, `ABORT`, `OPEN`, `GETSTATUS`, `LASTREPLY`, `COPY [REPLY]`, `QUIT`
- **MCP on AROS**: CoolCat's `mcpattach`/`mcpserver` bridge gives the host engine AROS tools (pairing, TLS + Bearer, `list_volumes`, etc.); O8(b) bench 18/18 on QEMU lane
- **Self-update**: `OCUpdate` checks signed feeds on GitHub Releases, downloads, verifies SHA-512 + Ed25519, swaps files on restart
- **No TCP/IP stack at start**: programs run without net.lib and report its absence gracefully
- **ABI v1 gates**: `mov %rax,%r12` == 0, no libpthread, ET_REL ELF artifacts

## What we deliberately do NOT do

- **Do not port `opencode serve` to C on AROS.** The server is a large TypeScript/Node application
  (HTTP API, SSE, WebSocket, SQLite store, model proxy, auth). Reimplementing it in C is a
  multi-month effort with no benefit over running it on a host.
- **Do not run the engine on AROS via Node/V8/Chromium (E1–E6).** That track (Node 22.23.1 on
  `aros-web`, Chromium 156) is blocked on licensing clarity, requires a tens-of-GB Chromium
  checkout, has unvalidated Node integration, and raises memory concerns on AROS hardware. The
  all-C client already delivers the full desktop experience.

## Deployment

1. Run `opencode serve --service` on a host (Linux VM, LAN box, or cloud).
2. Install OpenCode v1.0.0 on AROS (AROS Contrib `network/opencode` or Aminet `.lha`).
3. Launch OpenCode on AROS, connect to `http://<host>:4096`, authenticate with password/pair code.
4. Optionally install `ocworker` on AROS and add it to `S:User-Startup` so host agents can operate
   on AROS files natively.

## See Also

- [All-C client design](c-client-design.md)
- [Phase 4 Desktop Parity](phase4-parity.md) (ARexx port, MCP, menus, clipboard)
- [Phase 5 Machine Worker](phase5-worker.md) (`ocworker`)
- [Phase 6 Updater and Release Pipeline](phase6-updater.md) (`OCUpdate`)
- Full plan: [PLAN.md](../../PLAN.md)
