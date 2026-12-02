# All-C Client Design (ocore-c)

> Sources: anomalyco/opencode protocol + httpapi-codegen @ 2.4.3; aros-development-team/contrib curl/openssl, 2026-12-02
> Raw: [C client inputs](../../raw/opencode/c-client-inputs.md); [AROS-contrib survey](../../raw/aros/aros-contrib-survey.md); [cli-rs architecture](../../raw/opencode/cli-rs-native-client-architecture.md); [machine link sources](../../raw/opencode/machine-link-protocol-sources.md)
> Updated: 2026-12-02

## Overview

Every AROS component is C. The protocol layer is **generated** from upstream `openapi.json` by our own generator, which copies the rules of upstream's `@opencode/httpapi-codegen`, so each upstream release is a regenerate + rebuild. Transport is contrib curl 8.21.0 + OpenSSL 4.0 (`OPENSSL_VERSION=$(OPENSSL_RELEASE).1`); JSON is jansson 2.14.1. The state store and event handling are handwritten C ports of upstream `cli-rs` `store`/`events`, with parity tests.

## Size of the generated surface

- `components.schemas`: 575; `V2Event` variants: 105; paths: 162.

> **Status: Outdated** (2026-12-02): these counts came from dev commit 47fd6e9. The pinned v2.4.3 spec has 561 schemas, 195 operations, 159 paths and 105 V2Event variants; see [Phase 1 Foundations](phase1-foundations.md).
- Event wire: SSE frames `{id?, event, data}` where `data` is a JSON string whose content schema is `V2Event` (`x-effect-stream` encoding `sse`).

## Generator (`tools/ocgen`, Python 3, runs on the Linux CI host)

Input `openapi.json`; output `gen/oc_types.h/.c`, `gen/oc_api.h/.c`, `gen/oc_events.h/.c`, `gen/manifest.json`.

| Upstream codegen rule | C mapping |
|---|---|
| Flatten path, query, header and struct payload fields into one input | one `struct oc_<op>_in` per endpoint |
| Non-struct payload = one `payload` field | `json_t *payload` |
| Unwrap exact `{ data: A }` envelopes; no-content → void | generated decoder returns `A` |
| Streaming success → stream | callback-based `oc_stream` |
| One stable `ClientError` | `oc_err` {kind, http_status, tag, message} |
| Commit generated source; CI fails when regeneration changes the tree | same, plus `manifest.json` of owned files |

C type rules (forward compatible, from cli-rs): unknown fields ignored but retained as `json_t *extra`; string enums → `enum` + `OC_UNKNOWN` + raw string; unions → tagged struct with `OC_VARIANT_UNKNOWN` holding `json_t *`; optional-nullable → `oc_opt` {absent, null, value}; branded IDs → distinct typedef'd structs (`oc_session_id`). Memory: every decoded object lives in a per-response arena (`oc_arena`) freed in one call — no per-field frees, fragmentation-friendly.

Hot paths (session, message, part, permission, form, event) get full typed structs; rarely used groups can be emitted as typed-input / `json_t*`-output to keep binary size down.

## Runtime modules (handwritten C)

| Module | Job | Ported from |
|---|---|---|
| `oc_net` | curl easy/multi wrapper on its own exec task; Basic auth; 401 → rediscover; never resend a possibly-delivered request | cli-rs `api/client.rs`, `follow.rs` |
| `oc_sse` | SSE parser, require `server.connected` first, silence timeout, reconnect, bounded batch queue, merge adjacent deltas | cli-rs `events.rs` |
| `oc_ws` | WebSocket via curl `CURLOPT_CONNECT_ONLY` + `curl_ws_*` | cli-rs `ws.rs` |
| `oc_store` | sessions, messages, parts, permissions, forms, projects, locations; change log of 256 revisions; `changes_since(rev)` | cli-rs `store` |
| `oc_local` | `cli.json`, pins, history in `ENVARC:OpenCode/` | cli-rs `local` |
| `oc_noise` | Noise XX on OpenSSL 4 (X25519, AES-256-GCM, SHA-256, HKDF, Ed25519) | core `machine/noise.ts`, `link.ts`, `frames.ts` |
| `oc_md` | Markdown → styled runs for the transcript class | upstream UI behaviour |

## AROS constraints on the C code

- curl is built `--disable-ipv6 --disable-socketpair` and links `-lmiami -lnet`; its build comment notes the AROS wakeup pipe cannot be made non-blocking — so drive curl from a dedicated network task with blocking/`multi_poll` timeouts and hand results to the UI task by message port + signal; never call curl from the Zune input loop.
- ABI flags on every object: `-mno-red-zone -fno-stack-protector -ffixed-r12` (+ toolchain `FIXED_REGISTERS`), SDK pinned by absolute path, `mov %rax,%r12` count = 0 in CI.
- No constructors in libraries; lazy init only. No `fork`; `IPTR` for pointer-sized values.

## See Also

- [Porting strategy](porting-strategy.md)
- [HTTP API and event stream](../opencode/http-api-and-event-stream.md)
- [Machine link protocol](../opencode/machine-link-protocol.md)
- [AROS-contrib components](../aros/aros-contrib-components.md)
