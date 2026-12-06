# AROS-contrib Components Relevant to the Port

> Sources: aros-development-team/contrib @ 2026-11-30 snapshot, 2026-12-02; contrib clone bd0afa84 and web search, 2026-12-06
> Raw: [AROS-contrib survey](../../raw/aros/aros-contrib-survey.md); [C client inputs](../../raw/opencode/c-client-inputs.md); [Git on AROS and Amiga](../../raw/aros/2026-12-06-git-on-aros-and-amiga.md)
> Updated: 2026-12-06

## Overview

AROS-contrib already ships every protocol-level building block an OpenCode client needs: HTTP (curl), TLS (openssl), JSON (jansson), compression (brotli, lz4), SQLite, Unicode (icu, harfbuzz), plus a Rust crosstool with an async runtime on bsdsocket. Gaps are UI widgets for rich Markdown/diff rendering and a terminal emulator class.

## Inventory, mapped to need

| Need | Contrib component | Verdict |
|---|---|---|
| HTTP/1.1 client, SSE, WebSocket | `development/libs/curl` (8.21.0; `--disable-ipv6 --disable-socketpair`, openssl, brotli) | use |
| TLS + crypto | `development/libs/openssl` (`OPENSSL_RELEASE=4.0`, version `.1`) | use; also X25519/Ed25519/AES-GCM for Noise |
| JSON | `development/libs/jansson` (2.14.1) | use |
| Compression | `brotli` (1.1.0), `lz4` (1.10.0) | optional |
| Local cache | `sqlite3`, `development/libs/sqlite3` | optional offline cache |
| Unicode / shaping | `icu`, `harfbuzz`, `fontconfig`, `cairo` | for a custom Markdown/code view |
| XML / misc | `libxml2`, `libpsl`, `boost` | not needed |
| Scripting | `development/compilers/lua`, `regina`, `rexx` | ARexx port + plugin scripting |
| Rust (not used: project is all C) | `development/rust/crates` (tokio-1.53.2, mio-1.2.4, ring-0.17.14, rustix-1.1.5, socket2, winit-0.30.13, iced-0.14.0, libsqlite3-sys, copypasta, open, filetime) | reuse upstream Rust client crates |
| GUI builders | `development/gui/muibuilder`, `chocolatecastle` | optional |
| MUI classes | `workbench/classes/mui`: thebar, toolbar, urltext, mailtext, popph, BWins | toolbar + clickable links |
| Threads | `workbench/libs/thread` | worker thread for network |
| Archives | `pack/unarc`, `xad_rar`, `workbench/libs/xad` | updater unpacking |
| Shell tools | `gnu/` coreutils, grep, sed, diffutils, patch, findutils, abc-shell, pdksh, tar, gzip | needed by agent tools on the AROS machine |
| SSH | `Networking/Apps/openssh` | tunnel to host server |
| Browser | `Networking/Apps/OWB` | cannot run the SolidJS web app; not a path |

## Notes

- No `git` in contrib: the agent's VCS endpoints work on the host; AROS-machine projects need a git port or host-side repo (open question).

  > **Status: Outdated** (2026-12-06)
  > contrib has git: `development/scm/git` builds git 2.55.0 with `--with-curl` (patch `v2.55.0-aros.diff`, 10850 lines), installed under `Developer:` by `contrib-development`. Not yet checked on the QEMU image or the Dell. Source: [Git on AROS and Amiga](../../raw/aros/2026-12-06-git-on-aros-and-amiga.md).

- Git on other Amiga systems: AmigaOS 4 has a Git 2.45 port (February 2026) and sgit (libgit2); MorphOS has Git 2.16.2; 68k AmigaOS has am-git. No libgit2 port for AROS was found.
- No Node/Bun/Deno: confirms the engine cannot run on AROS.

## See Also

- [AROS Rust toolchain](aros-rust-toolchain.md)
- [AROS core Zune and libs](aros-core-zune-and-libs.md)
- [Porting strategy](../port/porting-strategy.md)
- [Packaging a Program for AROS Contrib](contrib-packaging.md)
