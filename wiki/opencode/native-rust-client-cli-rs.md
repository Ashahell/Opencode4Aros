# Native Rust Client (cli-rs / opencode-native)

> Sources: anomalyco/opencode packages/cli-rs @ 2.4.3, 2026-12-02; project work log, 2026-12-04
> Raw: [Phase 4 findings](../../raw/port/2026-12-04-phase4-findings.md); [cli-rs README + architecture](../../raw/opencode/cli-rs-native-client-architecture.md); [monorepo snapshot](../../raw/opencode/monorepo-snapshot-2.4.3.md)
> Updated: 2026-12-04

## Overview

Upstream already maintains a non-JS client: `opencode-native`, a Rust CLI/TUI that "is a client of the TypeScript `opencode` server and talks to it over HTTP". It "does not ship yet". Its layered crates and its parity discipline are the best template — and a candidate code source — for the AROS desktop.

> **Status: Outdated** (2026-12-02)
> Reuse of these crates is dropped (project is all C). cli-rs remains the behavioural reference: `ocore-c` ports `events`, `store`, `follow` and `local` logic to C and reuses its test cases. See [All-C client design](../port/c-client-design.md).

## Crates worth reusing on AROS

| Crate | Content | AROS use |
|---|---|---|
| `api-types` | generated types + request builders, no transport | reuse as-is |
| `api` | HTTP client, event stream, WebSockets (reqwest, rustls on ring) | reuse; transport may need AROS patches |
| `store` | client copy of server state fed by events, change revisions | reuse; drives the Zune UI |
| `service` | find/probe/start server | partial: AROS never starts a local server |
| `local` | shared client files (`cli.json`, storage, pins) | port path layer to AROS volumes |
| `tui`, `ui`, `opentui` | terminal UI | not used (desktop is Zune) |

## Codegen and parity

- `script/gen/api.ts` generates the Rust client from `ClientApi` in `@opencode/protocol`: one request builder per endpoint, methods named by path (`session.message.get` → `session_message_get`).
- Behaviour is held to the TS client; deliberate differences are files in `parity/deviations/`. An AROS port should keep its own deviations directory in the same format. The port does: `parity/deviations/AR01`..`AR07`, with an "AROS:" paragraph in place of "Rust:" (see [Phase 4 Desktop Parity](../port/phase4-parity.md)).
- The store keeps the last 256 flush revisions; views ask `changes_since(seen)` — a natural fit for a MUI notify loop.

## Toolchain facts

- Rust toolchain `channel = "1.99.1"`.
- Dependencies include `tokio` 1.53, `reqwest` 0.13 (`rustls-no-provider`), `rustls` 0.23 on `ring` 0.17, `tokio-tungstenite` 0.30, `notify` 8, `rustix` 1.
- TLS is HTTP/1.1 only, "as Bun's fetch speaks".

## See Also

- [AROS Rust toolchain](../aros/aros-rust-toolchain.md)
- [HTTP API and event stream](http-api-and-event-stream.md)
