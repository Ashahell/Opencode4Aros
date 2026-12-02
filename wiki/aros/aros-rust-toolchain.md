# AROS Rust Toolchain and Patched Crates

> Sources: aros-development-team/contrib development/rust README; AROS core tools/crosstools listing, 2026-12-02
> Raw: [AROS-contrib survey](../../raw/aros/aros-contrib-survey.md); [AROS core listing](../../raw/aros/aros-core-tree-listing.md)
> Updated: 2026-12-02

## Overview

AROS has a Rust crosstool (`configure --enable-rust`, `tools/crosstools/rust`) next to `gnu` and `llvm`. Contrib carries AROS patches for an async stack: "`tokio`/`mio`/`socket2`/`errno` (an async runtime whose I/O driver waits in bsdsocket's `WaitSelect()`, woken by an exec signal)", plus `ring`, `rustix`, `libsqlite3-sys`, `winit` on Intuition and `iced`. This makes compiling upstream's Rust client crates (`api-types`, `api`, `store`) for AROS realistic.

> **Status: Outdated** (2026-12-02)
> The project decided on an all-C stack; this toolchain is not used. Kept as reference. See [All-C client design](../port/c-client-design.md).

## How crates are patched

- Diffs live in `contrib/development/rust/crates/*-aros.diff` and are injected via generated `[patch.crates-io]` cargo configs (`$(CONTRIB_RUST_CARGO)`).
- Builds are `--offline` after one `cargo fetch` per program snapshot.

## Gap analysis against cli-rs dependencies

| cli-rs dep | AROS status |
|---|---|
| tokio 1.53 | patched (tokio-1.53.2) |
| ring 0.17 | patched (ring-0.17.14) |
| rustix 1 | patched (rustix-1.1.5) |
| reqwest 0.13 / hyper / rustls | pure Rust on top of tokio+ring — expected to build; verify |
| rustls-platform-verifier | needs an AROS root store → use `webpki-roots` feature |
| tokio-tungstenite 0.30 | pure Rust — expected to build |
| notify 8 | no AROS backend → disable (`OPENCODE_FILEWATCHER_DISABLE`) or add DOS `StartNotify` backend |
| opentui (native lib) | not needed for the desktop |

Toolchain version skew: upstream pins Rust `1.99.1`; the AROS crosstool version must be checked and possibly bumped.

## See Also

- [Native Rust client](../opencode/native-rust-client-cli-rs.md)
- [AROS-contrib components](aros-contrib-components.md)
