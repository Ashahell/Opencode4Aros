# OpenCode HTTP API and Event Stream

> Sources: anomalyco/opencode @ 2.4.3 (protocol, server, specs/v2), 2026-12-02; project work log, 2026-12-04
> Raw: [Phase 4 findings](../../raw/port/2026-12-04-phase4-findings.md); [monorepo snapshot](../../raw/opencode/monorepo-snapshot-2.4.3.md); [event stream spec](../../raw/opencode/v2-specs-event-stream-architecture.md); [auth/pairing sources](../../raw/opencode/server-auth-pairing-sources.md); [cli-rs architecture](../../raw/opencode/cli-rs-native-client-architecture.md)
> Updated: 2026-12-04

## Overview

The client contract is the `HttpApi` assembled in `@opencode/protocol`, exported as `packages/protocol/openapi.json` (OpenAPI 3.1.0, 162 paths). Live state comes from one SSE endpoint, `GET /api/event`. Auth is HTTP Basic with the fixed username `opencode` and the service password, or a signed session token from pairing. An AROS client needs exactly: HTTP/1.1 + TLS, JSON, SSE, and (for terminals) WebSocket.

## Endpoints

- 162 paths; largest groups by operation count: `session` 44, `experimental` 43, `integration` 12, `persistentPty` 11, `mcp` 8, `permission` 8, `pty` 7.
- SSE endpoints: `GET /api/event` and `GET /api/experimental/session/{sessionID}/log`.
- Attachments: the TypeScript app sends natively readable media inline up to 20 MiB and uploads other files with `experimental.file.write` into the server's `tmp/uploads`, then passes the path. A remote client with no shared disk can also send any file inline as a `data:` URL.
- A session's messages come as `{data:[...], cursor:{previous,next}}`, newest first, with types `user`, `assistant` and `idle`.
- "Generated clients follow the assembled public `HttpApi`." The spec info says "Experimental HttpApi surface" with version `0.0.1` — the API is versioned by OpenCode release, not by the spec.

## Event feed rules (client obligations)

- The stream must start with `server.connected`; a silent stream is replaced; a disconnect reconnects; resync on the next `server.connected` (cli-rs).
- Server side, each connection gets a dropping queue of 4,096 frames; overflow terminates only that connection ("A connection has an independent finite lag budget").
- Events are global across locations; the client filters by location metadata itself.

## Auth and pairing

- `username: "opencode"`; password from the service (`opencode service get password` in dev scripts).
- Pairing codes: 16 random bytes base64url, TTL `Duration.minutes(5)`.
- Session tokens `expires.hmac`, `SESSION_TTL_SECONDS = 30 * 24 * 60 * 60`; rotating the password revokes all sessions.
- On 401 or connect failure, re-discover the service before surfacing the error; never retry a request that may have reached the old service (cli-rs `follow.rs`).

## Forward compatibility rules (from cli-rs codegen)

Unknown fields ignored; string enums get an `Unknown(String)` variant; object unions an `Unknown(Value)` variant; optional-nullable kept as two states. An AROS client must adopt the same rules so a newer host never breaks it.

## See Also

- [Native Rust client](native-rust-client-cli-rs.md)
- [Porting strategy](../port/porting-strategy.md)
