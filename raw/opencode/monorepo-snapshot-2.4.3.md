# OpenCode monorepo snapshot: packages, versions, desktop deps, OpenAPI summary

> Source: https://github.com/anomalyco/opencode/tree/47fd6e928cf9268ca2492ca15c508d6229bd941f
> Collected: 2026-12-02
> Published: Unknown

Commit: 47fd6e928cf9268ca2492ca15c508d6229bd941f (Wed Dec 2 12:44:10 2026 +0100)

## root package.json
```json
{
  "$schema": "https://json.schemastore.org/package.json",
  "name": "opencode",
  "description": "AI-powered development tool",
  "version": "2.4.3",
  "private": true,
  "type": "module",
  "packageManager": "bun@1.4.4",
  "scripts": {
    "dev": "bun run --cwd packages/cli src/index.ts",
    "dev:live": "sh -c 'OPENCODE_TUI_CHANNEL=dev OPENCODE_PASSWORD=\"$(opencode service get password)\" exec bun run dev \"$@\" --server \"$(opencode service status)\"' --",
    "dev:vite": "bun run --cwd packages/cli --conditions=browser dev/vite.ts",
    "dev:vite:live": "sh -c 'OPENCODE_TUI_CHANNEL=dev OPENCODE_PASSWORD=\"$(opencode service get password)\" exec bun run dev:vite \"$@\" --server \"$(opencode service status)\"' --",
    "dev:desktop": "bun --cwd packages/desktop dev",
    "dev:web": "bun --cwd packages/app dev",
    "dev:site": "bun run --cwd services/site dev",
    "lint": "oxlint && ast-grep scan -c script/ast-grep/gui-plugins/sgconfig.yml && ast-grep scan --rule script/ast-grep/dialog-size.yml packages && bun script/sdk-docs.ts && bun script/check-greys.ts",
    "lint:changed": "bun script/lint-changed.ts",
    "lint:effect-patterns": "ast-grep scan -c script/ast-grep/sgconfig.yml packages/util/src packages/core/src packages/server/src packages/protocol/src packages/cli/src",
    "lint:effect-simplifications": "ast-grep scan -c script/ast-grep/effect-simplifications/sgconfig.yml --off=unused-suppression packages",
    "test:lint-rules": "ast-grep test -c script/ast-grep/sgconfig.yml",
    "test:effect-simplification-rules": "ast-grep test -c script/ast-grep/effect-simplifications/sgconfig.yml",
    "typecheck": "bun turbo typecheck --concurrency=3",
    "typecheck:tsc": "bun turbo typecheck:tsc --concurrency=3",
    "check": "bun run lint && bun run typecheck",
    "typecheck:profile": "bun script/profile-typecheck.ts",
    "typecheck:profile:packages": "bun script/profile-typecheck-packages.ts",
    "pack": "bun run script/pack.ts",
    "upgrade-opentui": "bun run script/upgrade-opentui.ts",
    "postinstall": "bun run --cwd packages/core fix-node-pty",
    "prepare": "husky",
    "random": "echo 'Random script'",
    "sso": "aws sso login --sso-session=opencode --no-browser",
    "test": "echo 'do not run tests from root' && exit 1"
  },
  "workspaces": {
    "packages": [
      "packages/*",
      "packages/plugins/*",
      "services/*",
      "packages/data/*"
    ],
    "catalog": {
      "@anomaly/tear": "0.1.0",
      "@anomaly/tear-browser": "0.1.0",
      "@effect/platform-node": "4.1.0",
      "@effect/platform-node-shared": "4.1.0",
      "@effect/sql-sqlite-bun": "4.1.0",
      "@effect/sql-sqlite-node": "4.1.0",
      "@npmcli/arborist": "9.4.0",
      "@types/bun": "1.4.3",
      "@hona/strobe": "0.44.1",
      "@types/cross-spawn": "6.0.6",
      "@octokit/rest": "22.0.0",
      "@opentui/core": "0.9.12",
      "@opentui/keymap": "0.9.12",
      "@opentui/solid": "0.9.12",
      "@tanstack/solid-virtual": "3.13.37",
      "@standard-schema/spec": "1.1.0",
      "@kobalte/core": "0.13.13",
      "@corvu/drawer": "0.2.4",
      "@types/luxon": "3.7.1",
      "@types/node": "24.12.2",
      "@types/semver": "7.7.1",
      "@tsconfig/node22": "22.0.2",
      "@tsconfig/bun": "1.0.9",
      "@cloudflare/workers-types": "4.20251008.0",
      "@pierre/diffs": "1.6.1",
      "@pierre/highlights": "0.2.0",
      "@solid-primitives/event-listener": "2.4.6",
      "@solid-primitives/media": "2.3.6",
      "@solid-primitives/resize-observer": "2.2.0",
      "@solid-primitives/storage": "4.4.0",
      "@tailwindcss/vite": "4.1.11",
      "diff": "8.0.4",
      "dompurify": "3.4.17",
      "drizzle-kit": "1.0.0-rc.5-ab785fc",
      "drizzle-orm": "1.0.0-rc.5-169397b",
      "effect": "4.1.0",
      "fast-check": "4.9.0",
      "cross-spawn": "7.0.6",
      "hono": "4.13.13",
      "fuzzysort": "3.1.0",
      "get-east-asian-width": "1.6.0",
      "luxon": "3.6.1",
      "marked": "18.0.11",
      "marked-shiki": "1.2.1",
      "@playwright/test": "1.60.0",
      "semver": "7.7.4",
      "typescript": "npm:@typescript/typescript6@6.0.2",
      "@typescript/native": "npm:typescript@7.1.0-beta",
      "zod": "4.6.7",
      "remeda": "2.26.0",
      "shiki": "4.4.3",
      "solid-list": "0.3.0",
      "string-width": "7.2.0",
      "tailwindcss": "4.1.11",
      "vite": "7.3.7",
      "@solidjs/meta": "0.29.4",
      "@solidjs/router": "1.0.0",
      "@solidjs/start": "2.1.0",
      "@sentry/solid": "10.71.0",
      "@sentry/vite-plugin": "5.4.0",
      "solid-js": "1.9.17",
      "solid-sonner": "0.3.1",
      "vite-plugin-solid": "2.11.10",
      "@lydell/node-pty": "1.2.0-beta.12"
    }
  },
  "devDependencies": {
    "@anomaly/tear": "catalog:",
    "@ast-grep/cli": "0.44.0",
    "@hona/strobe": "catalog:",
    "@opencode/client": "workspace:*",
    "@oxlint/plugins": "1.93.0",
    "@tsconfig/bun": "catalog:",
    "@types/bun": "catalog:",
    "@types/mime-types": "3.0.1",
    "@types/react": "19.2.17",
    "@typescript/native": "catalog:",
    "glob": "13.0.5",
    "husky": "9.1.7",
    "oxlint": "1.93.0",
    "prettier": "3.6.2",
    "semver": "^7.6.0",
    "turbo": "2.10.2"
  },
  "dependencies": {
    "@opencode/plugin": "workspace:*",
    "@opencode/script": "workspace:*",
    "typescript": "catalog:"
  },
  "repository": {
    "type": "git",
    "url": "https://github.com/anomalyco/opencode"
  },
  "license": "MIT",
  "prettier": {
    "semi": false,
    "printWidth": 120
  },
  "trustedDependencies": [
    "esbuild",
    "node-pty",
    "protobufjs",
    "electron"
  ],
  "overrides": {
    "@opentui/core": "catalog:",
    "@opentui/keymap": "catalog:",
    "@opentui/solid": "catalog:",
    "@effect/platform-node-shared": "catalog:",
    "@types/bun": "catalog:",
    "@types/node": "catalog:",
    "bun-types": "1.4.4",
    "effect": "catalog:",
    "open": "11.0.4",
    "solid-js": "catalog:"
  },
  "patchedDependencies": {
    "@ai-sdk/openai-compatible@2.0.41": "patches/@ai-sdk%2Fopenai-compatible@2.0.41.patch",
    "@dnd-kit/dom@0.5.0": "patches/@dnd-kit%2Fdom@0.5.0.patch",
    "@npmcli/agent@4.0.2": "patches/@npmcli%2Fagent@4.0.2.patch",
    "@silvia-odwyer/photon-node@0.3.4": "patches/@silvia-odwyer%2Fphoton-node@0.3.4.patch",
    "@standard-community/standard-openapi@0.2.9": "patches/@standard-community%2Fstandard-openapi@0.2.9.patch",
    "solid-js@1.9.17": "patches/solid-js@1.9.17.patch",
    "@ai-sdk/mistral@3.0.51": "patches/@ai-sdk%2Fmistral@3.0.51.patch",
    "gcp-metadata@8.1.2": "patches/gcp-metadata@8.1.2.patch",
    "pacote@21.5.1": "patches/pacote@21.5.1.patch",
    "@ai-sdk/google@3.0.73": "patches/@ai-sdk%2Fgoogle@3.0.73.patch",
    "@tanstack/virtual-core@3.17.8": "patches/@tanstack%2Fvirtual-core@3.17.8.patch",
    "@ff-labs/fff-bun@0.10.5": "patches/@ff-labs%2Ffff-bun@0.10.5.patch",
    "vite@8.2.4": "patches/vite@8.2.4.patch",
    "@corvu/drawer@0.2.4": "patches/@corvu%2Fdrawer@0.2.4.patch",
    "app-builder-lib@26.15.7": "patches/app-builder-lib@26.15.7.patch",
    "electron-updater@6.8.9": "patches/electron-updater@6.8.9.patch",
    "@pierre/trees@1.0.0-beta.6": "patches/@pierre%2Ftrees@1.0.0-beta.6.patch",
    "@brendonovich/vite-plugin-opencode@0.1.3": "patches/@brendonovich%2Fvite-plugin-opencode@0.1.3.patch",
    "@modelcontextprotocol/client@2.4.0": "patches/@modelcontextprotocol%2Fclient@2.4.0.patch",
    "@kobalte/core@0.13.13": "patches/@kobalte%2Fcore@0.13.13.patch",
    "bun-pty@0.4.11": "patches/bun-pty@0.4.11.patch"
  }
}
```
## packages
- ai: @opencode/ai 2.4.3
- app: @opencode/app 2.4.3
- client: @opencode/client 2.4.3
- cli: @opencode/cli 2.4.3
- cli-rs: @opencode/cli-rs None
- codemode: @opencode/codemode 2.4.3
- core: @opencode/core 2.4.3
- desktop: @opencode/desktop 2.4.3
- gui-plugins: @opencode/gui-plugins 2.4.3
- httpapi-codegen: @opencode/httpapi-codegen 2.4.3
- http-recorder: @opencode/http-recorder 2.4.3
- lab: @opencode/stories None
- latex: @opencode/latex 2.4.3
- locale: @opencode/locale 2.4.3
- merman: @opencode/merman 2.4.3
- nav-menus: @opencode/nav-menus 2.4.3
- patchmark: @opencode/patchmark 2.4.3
- plugin-browser: @opencode/plugin-browser 2.4.3
- plugin: @opencode/plugin 2.4.3
- protocol: @opencode/protocol 2.4.3
- schema: @opencode/schema 2.4.3
- script: @opencode/script None
- sdk: @opencode/sdk 2.4.3
- server: @opencode/server 2.4.3
- session-ui: @opencode/session-ui 2.4.3
- simulation: @opencode/simulation 2.4.3
- theme: @opencode/theme 2.4.3
- tui: @opencode/tui 2.4.3
- ui: @opencode/ui 2.4.3
- util: @opencode/util 2.4.3

## packages/desktop/package.json
```json
{
  "name": "@opencode/desktop",
  "private": true,
  "version": "2.4.3",
  "type": "module",
  "license": "MIT",
  "homepage": "https://opencode.ai",
  "author": {
    "name": "OpenCode",
    "email": "hello@opencode.ai"
  },
  "scripts": {
    "typecheck": "bun check --no-script -b",
    "typecheck:tsc": "tsc -b",
    "test": "bun test --timeout 30000",
    "dev": "bun run script/dev.ts",
    "migration": "bun run script/migration.ts",
    "build": "bun run script/build.ts",
    "pack": "bun run script/pack.ts",
    "preview": "electron-vite preview"
  },
  "main": "./out/main/index.js",
  "dependencies": {
    "@zip.js/zip.js": "2.7.62",
    "electron-context-menu": "5.0.0",
    "electron-log": "^5",
    "electron-updater": "6.8.9",
    "ffi-rs": "1.3.7",
    "lighthouse": "13.4.1"
  },
  "devDependencies": {
    "@brendonovich/vite-plugin-opencode": "0.1.3",
    "@effect/platform-node": "catalog:",
    "@hona/strobe": "catalog:",
    "@lydell/node-pty": "catalog:",
    "@opencode/app": "workspace:*",
    "@opencode/gui-plugins": "workspace:*",
    "@opencode/plugin": "workspace:*",
    "@opencode/client": "workspace:*",
    "@opencode/schema": "workspace:*",
    "@opencode/ui": "workspace:*",
    "@sentry/solid": "catalog:",
    "@solidjs/router": "catalog:",
    "@types/bun": "catalog:",
    "@types/node": "catalog:",
    "@typescript/native": "catalog:",
    "app-builder-lib": "26.15.7",
    "drizzle-kit": "catalog:",
    "drizzle-orm": "catalog:",
    "effect": "catalog:",
    "electron": "44.9.1",
    "electron-builder": "26.15.7",
    "electron-vite": "6.0.0-beta.1",
    "magic-string": "0.30.21",
    "solid-js": "catalog:",
    "typescript": "catalog:",
    "vite": "8.2.4"
  },
  "optionalDependencies": {
    "@lydell/node-pty-darwin-arm64": "1.2.0-beta.12",
    "@lydell/node-pty-darwin-x64": "1.2.0-beta.12",
    "@lydell/node-pty-linux-arm64": "1.2.0-beta.12",
    "@lydell/node-pty-linux-x64": "1.2.0-beta.12",
    "@lydell/node-pty-win32-arm64": "1.2.0-beta.12",
    "@lydell/node-pty-win32-x64": "1.2.0-beta.12"
  }
}
```
## packages/protocol/openapi.json summary (computed)
openapi 3.1.0 | info {'title': 'opencode HttpApi', 'version': '0.0.1', 'description': 'Experimental HttpApi surface for selected instance routes.'}
paths: 162
operations by tag: {'session': 44, 'experimental': 43, 'integration': 12, 'persistentPty': 11, 'mcp': 8, 'permission': 8, 'pty': 7, 'generate': 6, 'filesystem': 6, 'vcs': 6, 'credential': 5, 'shell': 5, 'plugin': 4, 'worktree': 4, 'server': 3, 'debug': 3, 'config': 3, 'location': 2, 'agent': 2, 'model': 2, 'voice': 2, 'provider': 2, 'project': 2, 'websearch': 2, 'form': 1, 'command': 1, 'skill': 1, 'rpc': 1, 'event': 1, 'reference': 1, 'migration': 1, 'usage': 1, 'flag': 1}
SSE endpoint: GET /api/experimental/session/{sessionID}/log
SSE endpoint: GET /api/event

## packages/cli-rs Cargo.toml + rust-toolchain.toml
```toml
[workspace]
members = ["crates/*"]
resolver = "3"

[workspace.package]
version = "0.1.0"
edition = "2024"
license = "MIT"
publish = false

[workspace.lints.rust]
unsafe_code = "deny"
# From Anomaly's shared Rust lint set, the ones the client already has no findings for, so it keeps none.
unsafe_op_in_unsafe_fn = "deny"
unused_must_use = "deny"

[workspace.lints.clippy]
await_holding_lock = "deny"
await_holding_refcell_ref = "deny"
dbg_macro = "deny"
todo = "warn"
# Every `unsafe` block states the invariant that makes it sound in a `// SAFETY:` comment.
undocumented_unsafe_blocks = "deny"

[workspace.dependencies]
opencode-acp = { path = "crates/acp" }
opencode-api = { path = "crates/api" }
opencode-api-types = { path = "crates/api-types" }
opencode-drive = { path = "crates/drive" }
opencode-latex = { path = "crates/latex" }
opencode-local = { path = "crates/local" }
opencode-mermaid = { path = "crates/mermaid" }
opencode-mini = { path = "crates/mini" }
opencode-parity = { path = "crates/parity" }
# Without their default features: `ts` (TypeScript TUI plugins on the JS host) is chosen by opencode-cli, so a build
# without it has no JS host anywhere (ts-feature).
opencode-plugin = { path = "crates/plugin", default-features = false }
opencode-plugin-abi = { path = "crates/plugin-abi", features = ["host"] }
opencode-service = { path = "crates/service" }
opencode-store = { path = "crates/store" }
opencode-tui = { path = "crates/tui", default-features = false }
opencode-ui = { path = "crates/ui" }
opencode-util = { path = "crates/util" }

# OpenTUI's Rust crates (`packages/rust` of anomalyco/opentui), pinned exactly to a release on crates.io. The crate
# has no native library: script/opentui-native.ts installs the release's, checked against its table; see README.md.
opentui = { version = "=0.9.12", features = ["static", "tokio", "tree-sitter"] }

# Expected third-party crates, declared once so steps rarely edit manifests. A crate takes one with
# `name.workspace = true` and adds features with `features = [...]`.
base64 = "0.23"
bytes = "1"
futures-util = { version = "0.3", default-features = false, features = ["std", "sink"] }
# The IDNA stub: `url` rejects non-ASCII hosts instead of pulling ICU4X (deviation A10-ascii-hosts). Pinned so a
# `cargo update` cannot bring 1.2 back.
idna_adapter = "=1.0.0"
indexmap = { version = "2", features = ["serde"] }
libc = "0.2"
log = { version = "0.4", features = ["std"] }
memchr = "2"
# Script plugins, behind opencode-plugin's default feature `script`: psychoscript's VM and compiler.
# Pinned to the `opencode-carrier` integration branch until the psychoscript changes land upstream.
psychoscript = { git = "https://github.com/anomalyco/psychoscript", rev = "52337cb6114aa93ad24e2303984257b41fda7c52" }
notify = "8"
percent-encoding = "2"
rand = "0.10"
regex = "1"
ring = "0.17"
# TLS is rustls on ring with the platform's roots, configured once in `opencode_api::transport`, for HTTP/1.1 only, as
# Bun's fetch speaks.
reqwest = { version = "0.13", default-features = false, features = ["rustls-no-provider", "json", "stream"] }
rustix = { version = "1", features = ["fs", "process"] }
rustls = { version = "0.23", default-features = false, features = ["ring", "std", "tls12"] }
rustls-platform-verifier = "0.7"
serde = { version = "1", features = ["derive"] }
serde_json = { version = "1", features = ["preserve_order", "raw_value"] }
sha1 = "0.11"
thiserror = "2"
tokio = { version = "1.53", features = ["rt-multi-thread", "macros", "sync", "time", "io-util", "process", "fs", "net", "signal"] }
tokio-tungstenite = { version = "0.30", features = ["rustls-tls-native-roots"] }
tokio-util = "0.7"
unicode-width = "0.2"
url = "2"
# Win32 calls, for opencode-util's `win` module only (DW1); each use adds its features there.
windows-sys = "0.61"

# Tree-sitter grammars for opencode-ui's `grammars` feature (crates/ui/src/grammars), pinned to
# the WASM releases packages/tui/src/parsers-config.ts loads where crates.io has them. The five opentui bundles take
# its versions.
tree-sitter-javascript = "0.25"
tree-sitter-md = "0.5"
tree-sitter-rust = "0.24"
tree-sitter-typescript = "0.23"
tree-sitter-zig = "1.1"
tree-sitter-bash = "=0.25.0"
tree-sitter-css = "=0.25.0"
tree-sitter-diff = "=0.1.0"
tree-sitter-go = "=0.25.0"
tree-sitter-html = "=0.23.2"
tree-sitter-json = "=0.24.8"
tree-sitter-python = "=0.23.6"
tree-sitter-yaml = "=0.7.2"
tree-sitter-agda = "=1.3.3"
tree-sitter-c = "=0.24.1"
tree-sitter-c-sharp = "=0.23.1"
tree-sitter-clojure-orchard = "0.2.9"
tree-sitter-cpp = "=0.23.4"
tree-sitter-elixir = "=0.3.5"
tree-sitter-haskell = "=0.23.1"
tree-sitter-hcl = { git = "https://github.com/tree-sitter-grammars/tree-sitter-hcl", tag = "v1.2.0" }
tree-sitter-java = "=0.23.5"
tree-sitter-julia = "=0.23.1"
tree-sitter-lua = "=0.5.0"
tree-sitter-make = "=1.1.1"
tree-sitter-nix = "0.3.0"
tree-sitter-php = "=0.24.2"
tree-sitter-r = "=1.2.0"
tree-sitter-ruby = "=0.23.1"
tree-sitter-scala = "=0.24.0"
tree-sitter-toml-ng = "=0.7.0"
tree-sitter-vim = "0.4.0"
tree-sitter-vue-next = "0.1.0"
tree-sitter-xml = "=0.7.0"

# File and line tables only, for the workspace and its dependencies: backtraces still show file and line, and a test
# binary's debug info is small enough to pass through the linker. Full debug info with `split-debuginfo = "unpacked"`
# left 30,700 `.dwo` files (4.8 GB) in a fresh target/ and about 600 MB more per edit in `tui`, which incremental
# builds never delete. `CARGO_PROFILE_DEV_DEBUG=true` brings full debug info back for a debugger. `test` inherits this.
[profile.dev]
debug = "line-tables-only"

# Dependencies optimised a little, which the workspace's tests run on: a workspace test run took 166 s instead of 185 s,
# for 8 to 14 s more in a cold build and 3% more in target/. The workspace's own crates stay at 0, so an edit rebuilds
# as fast as before (opt-level 1 for them took an edit in tui from 5 s to 9-25 s). Full optimisation for the ones that
# do the most work in the tests: OpenTUI's Rust side, JSON, and tree-sitter's runtime.
[profile.dev.package."*"]
opt-level = 1

[profile.dev.package.opentui]
opt-level = 3

[profile.dev.package.serde_json]
opt-level = 3

[profile.dev.package.tree-sitter]
opt-level = 3

# The idna_adapter stub debug-asserts that an ASCII host character is lowercase, and `idna` instantiates it.
# tower-http resolves a redirect's `Location` with `Url::join` before reqwest consults its redirect policy, so
# with `Policy::none()` a `Location` such as `https://B%C3%BCcher.example` still reaches the stub
# (A10-ascii-hosts). Every other parse goes through `js::parse_url`/`join_url` first.
[profile.dev.package.idna]
debug-assertions = false

[profile.dev.package.idna_adapter]
debug-assertions = false

[profile.release]
debug = "line-tables-only"

# The performance scenarios (`bun run perf`): release code generation, without the line tables and in more units, so
# compiling the TUI's test binary fits in 4 GB.
[profile.perf]
inherits = "release"
debug = false
codegen-units = 64

[profile.dist]
inherits = "release"
lto = "fat"
codegen-units = 1
# The toolchain the client builds and is checked with: OpenTUI's (packages/rust/rust-toolchain.toml).
# rustup installs it on first use; a toolchain without rustup ignores this file, so keep it at this version, as a
# newer clippy can fail on one side only. rust-src is what script/check-target.sh builds the other targets' std from.
[toolchain]
channel = "1.99.1"
profile = "minimal"
components = ["rustfmt", "clippy", "rust-src"]
```
