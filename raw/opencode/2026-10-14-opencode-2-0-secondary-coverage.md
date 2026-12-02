# OpenCode 2.0 release: secondary press coverage (quoted extracts)

> Source: https://www.layer3labs.io/guides/opencode-2-explained ; https://www.dylandifilippo.dev/journal/articles/opencode-2-release ; https://blog.margrop.net/en/post/opencode-2-architecture-refactor-and-upgrade-guide/ (https://thenewstack.io/opencode-2-shared-service/ returned HTTP 403)
> Collected: 2026-12-02
> Published: 2026-10-14

Note: extracts were gathered by a fetch agent; only the quoted phrases are verbatim. The primary announcement is https://anoma.ly/notes/opencode-2-0/ (not fetched). Treat Margrop figures as unverified.

## Di Filippo (dated 12 October 2026)
- "Terminal, web and desktop interfaces talk to one local background process."
- "the server API is completely different."
- "1.0 plugins are incompatible"
- "Code Mode turns MCP and OpenAPI operations into functions that can be composed in small scripts."
- @opencode/sdk "embeds the same engine but remains in development."

## Layer3 Labs (updated Oct 14, 2026)
- "the server runs as a background service. The server starts automatically as a single background service on your local machine."
- "@opencode/client automatically discovers this local background service when initialized."
- @opencode/client "connects over HTTP to a server that is already running."
- @opencode/sdk "runs without opening an HTTP listener" and "speaks the standard OpenCode server protocol so any OpenCode client can connect."
- "Anomaly rebuilt the application programming interface (API) completely from scratch."
- "nearly every core capability operates as an internal plugin (80+ internal plugins)."
- "Terminal user interface plugins have transitioned from experimental status to stable, powered by OpenTUI."
- "Teams can also expose the background service to remote machines and link environments using /pair or the opencode pair command."
- Install: `curl -fsSL https://opencode.ai/v2/install | bash`; upgrade from 1.x with `opencode upgrade --major`.

## Margrop blog (2026-10-14) — unverified
- `opencode serve --daemon --port 4096`; default port 4096 on localhost; health probe `/health`.
- "1.19.2" named as the last 1.x.
- `tui.json` replaced by `~/.config/opencode/cli.json`.
