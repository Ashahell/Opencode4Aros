# Porting Strategy: OpenCode 2.x on AROS

> Sources: [OpenCode 2.x architecture](../opencode/opencode-2-architecture.md); [Native Rust client](../opencode/native-rust-client-cli-rs.md); [Machine link](../opencode/machine-link-protocol.md); [AROS Rust toolchain](../aros/aros-rust-toolchain.md); [AROS core Zune](../aros/aros-core-zune-and-libs.md)
> Raw: [C client inputs](../../raw/opencode/c-client-inputs.md); [monorepo snapshot](../../raw/opencode/monorepo-snapshot-2.4.3.md); [cli-rs architecture](../../raw/opencode/cli-rs-native-client-architecture.md); [AROS-contrib survey](../../raw/aros/aros-contrib-survey.md); [JavaScript on AROS](../../raw/aros/2026-12-06-javascript-on-aros.md); [Terminills aros-web](../../raw/aros/2026-12-06-terminills-aros-web-node.md); [E0 on Node 22](../../raw/port/2026-12-06-e0-node22-feasibility.md); [Blood on AROS](../../raw/port/2026-12-29-blood-on-aros.md)
> Updated: 2026-12-29

## Overview

Split OpenCode along the line upstream already drew: the TypeScript engine stays on a host (Linux/macOS VM, LAN box, or cloud), and AROS gets two native components — **OpenCode Desktop for AROS** (Zune GUI) and **opencode-machine** (worker that executes the agent's file and process operations on AROS volumes). **Everything on AROS is C.** A shared C core (`ocore-c`), whose protocol layer is generated from upstream `openapi.json`, makes each upstream release a regeneration + rebuild rather than a rewrite. Design: [All-C client design](c-client-design.md).

## Decision: all C (project decision, 2026-12-02)

```
 AROS (all C)                                     Host (Linux/macOS/cloud)
 ┌──────────────────────────────────────┐        ┌───────────────────────────┐
 │ OpenCode (Zune/MUI)                  │  HTTP  │ opencode serve --service  │
 │   └─ ocore-c: generated oc_api/types/│◄──SSE──┤  @opencode/server         │
 │      events + oc_net/sse/ws/store    │  WS    │  @opencode/core           │
 │      (curl + OpenSSL + jansson)      │        │   machine link  ▲         │
 │ OpenCode-Machine (C, oc_noise)       │──Noise─┼─────────────────┘         │
 └──────────────────────────────────────┘  over WS└───────────────────────────┘
```

## Superseded: Rust core layering

```
 AROS                                             Host (Linux/macOS/cloud)
 ┌──────────────────────────────────────┐        ┌───────────────────────────┐
 │ OpenCode.app  (C, Zune/MUI)          │        │ opencode serve --service  │
 │   ├─ views: sessions, chat, diff ... │  HTTP  │  @opencode/server         │
 │   └─ libopencode_aros (Rust staticlib│◄──SSE──┤  @opencode/core           │
 │       = api-types + api + store,     │  WS    │                           │
 │         C ABI via cbindgen)          │        │   machine link  ▲         │
 │ opencode-machine (C or Rust daemon)  │──Noise─┼─────────────────┘         │
 │   fs/process ops on AROS volumes     │  over  │                           │
 └──────────────────────────────────────┘  WS    └───────────────────────────┘
```

> **Status: Outdated** (2026-12-02)
> The project chose an all-C stack; the Rust core below is no longer planned. Kept for the record. Current design: [All-C client design](c-client-design.md).

1. **Core (`libopencode_aros`)** — upstream `opencode-api-types`, `opencode-api`, `opencode-store` compiled for `x86_64-aros` with the contrib Rust crosstool; a thin `ffi` crate exposes a C ABI (handles, JSON-in/JSON-out calls, change-revision polling, exec-signal wakeups). Fallback if Rust is blocked: C client generated from `openapi.json` on curl + jansson + openssl.
2. **Desktop (C + Zune)** — fully native: MUI Application/Windows, Listtree, TextEditor, custom transcript class, ARexx port, AppIcon, Locale catalogs, Prefs. No web engine.
3. **Machine worker** — implements machine-link protocol 3 (Noise XX + fs + process). Lets the agent edit AROS source trees and run AROS commands (`gcc`, `make`, `lha`).

## Why not the alternatives

| Option | Rejected because |
|---|---|
| Run the TS engine on AROS | needs Bun/Node JIT, node-pty, mmap; no Node-compatible runtime exists (contrib's SpiderMonkey 128 ESR, added 2026, is an engine library with no Node API; its JIT takes one 140 MB block). Since 2026-12-06 open: Terminills' `aros-web` (outside contrib, source only, QEMU-validated) has Node 22.23.1 with libuv and npm; untried for the engine, which also needs node-pty and native SQLite. E0 (2026-12-06): the bundle runs on Linux Node 22.23.1 with a one-function shim, natives node-pty and ripgrep, about 490 MB peak ([E0](engine-on-node22.md)) |
| Embed web UI via OWB | OWB WebKit is far too old for the SolidJS app |
| Hand-written C client without codegen | every upstream API change becomes manual work; fails the updatable goal |
| Rust core from upstream cli-rs crates | project prefers all C (one toolchain, m68k/PPC stay possible) |
| Port the app to Blood | no upstream AROS target, pre-alpha, and Zune and networking stay C calls anyway. Our fork can build self-contained modules as C libraries: [Blood on AROS](blood-on-aros.md) |
| Port the Rust TUI only | not a native desktop; not C |

## See Also

- [All-C client design](c-client-design.md)
- [Upstream tracking](upstream-tracking.md)
- [Blood on AROS](blood-on-aros.md)
- [Risks and open questions](risks-and-open-questions.md)
- Full plan: [PLAN.md](../../PLAN.md)
