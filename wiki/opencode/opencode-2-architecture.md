# OpenCode 2.x Architecture

> Sources: anomalyco/opencode monorepo @ 2.4.3, 2026-12-02; Layer3 Labs / Di Filippo / Margrop press coverage, 2026-10-14
> Raw: [monorepo snapshot](../../raw/opencode/monorepo-snapshot-2.4.3.md); [secondary coverage](../../raw/opencode/2026-10-14-opencode-2-0-secondary-coverage.md); [specs/v2](../../raw/opencode/v2-specs-event-stream-architecture.md); [process-daemon](../../raw/opencode/process-daemon-readme.md)
> Updated: 2026-12-02

## Overview

OpenCode 2.0 (released 12 October 2026 per Di Filippo) moved every client — terminal, web, desktop, scripts — onto one shared background service. Mainline is now 2.4.3 (`"version": "2.4.3"` in the root package.json). The engine is TypeScript on Bun (`"packageManager": "bun@1.4.4"`) built with Effect (`@effect/platform-node` 4.1.0). Clients are thin: they find or start the service, call its HTTP API and follow its SSE event feed.

## Service model

- "Terminal, web and desktop interfaces talk to one local background process." (Di Filippo)
- The service can be exposed to remote machines: "link environments using /pair or the opencode pair command" (Layer3).
- Clients resolve a server in order: `--server <url>`, `--standalone`, a ready registration in the state directory, else start `<opencode> serve --service` (see [native client](native-rust-client-cli-rs.md)).
- 1.x plugins and the 1.x server API are incompatible with 2.x.

## Package map (what matters for a port)

| Package | Role | Port relevance |
|---|---|---|
| `@opencode/core` | runtime, sessions, tools, machines | stays on the host |
| `@opencode/server` | HttpApi server, auth, pairing, event feed | stays on the host |
| `@opencode/protocol` | endpoint definitions + `openapi.json` | **source of truth for codegen** |
| `@opencode/schema` | public domain shapes and event payloads | codegen input |
| `@opencode/client` | TS network client | reference behaviour |
| `@opencode/cli-rs` | Rust CLI/TUI client (`opencode-native`) | **reusable crates for AROS** |
| `@opencode/desktop` | Electron app (`electron-updater` 6.8.9) | UX reference only |
| `@opencode/app`, `ui`, `session-ui` | SolidJS web UI | UX reference only |
| `process-daemon` | Rust PTY service (portable-pty + libghostty-vt) | not needed on AROS |
| `services/update` | Cloudflare update Worker | model for our feed |

## Consequences for AROS

The engine needs Bun/Node, native modules (`node-pty`, SQLite) and a JIT JS runtime; none exist on AROS (no mmap, vfork-only). The engine therefore runs on a host (Linux/macOS/cloud) and AROS runs **clients**: the native desktop, and a "machine" worker so tools act on AROS files. See [porting strategy](../port/porting-strategy.md).

## See Also

- [HTTP API and event stream](http-api-and-event-stream.md)
- [Machine link protocol](machine-link-protocol.md)
- [Update and release channels](update-and-release-channels.md)
