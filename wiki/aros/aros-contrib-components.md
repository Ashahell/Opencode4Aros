# AROS-contrib Components Relevant to the Port

> Sources: aros-development-team/contrib @ 2026-11-30 snapshot, 2026-12-02; contrib clone bd0afa84 and web search, 2026-12-06 (git, JavaScript)
> Raw: [AROS-contrib survey](../../raw/aros/aros-contrib-survey.md); [C client inputs](../../raw/opencode/c-client-inputs.md); [Git on AROS and Amiga](../../raw/aros/2026-12-06-git-on-aros-and-amiga.md); [JavaScript on AROS](../../raw/aros/2026-12-06-javascript-on-aros.md); [Terminills aros-web](../../raw/aros/2026-12-06-terminills-aros-web-node.md); [Git on the machines](../../raw/aros/2026-12-06-git-on-the-machines.md); [Git cross-build and tests](../../raw/aros/2026-12-06-git-cross-build-and-tests.md)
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
  > contrib has git: `development/scm/git` builds git 2.55.0 with `--with-curl` (patch `v2.55.0-aros.diff`, 10850 lines), installed under `Developer:` by `contrib-development`. Not installed on the QEMU image or the Dell (checked 2026-12-06, [Git on the machines](../../raw/aros/2026-12-06-git-on-the-machines.md)). Built here with the project toolchain and four extra fixes (`NIL:` for `/dev/null`, no volume requesters, no TCP/IP needed for local commands, error routines after vfork): local commands work on both machines, but clone needs git child processes, which fail on QEMU's posixc.library 0.40 (shared descriptors) and hang on the Dell's 0.42 (`git fsck`). See [Git cross-build and tests](../../raw/aros/2026-12-06-git-cross-build-and-tests.md). Source: [Git on AROS and Amiga](../../raw/aros/2026-12-06-git-on-aros-and-amiga.md).

- Git on other Amiga systems: AmigaOS 4 has a Git 2.45 port (February 2026) and sgit (libgit2); MorphOS has Git 2.16.2; 68k AmigaOS has am-git. No libgit2 port for AROS was found.
- No Node/Bun/Deno: confirms the engine cannot run on AROS.

  > **Status: Outdated** (2026-12-06)
  > Not in contrib, but Node exists for AROS outside it: Terminills' `aros-web` has Node 22.23.1 as a native runtime with npm, `uv1.library` (libuv), a resident V8 library and an Electron-compatible layer, next to `chromium-aros-patches` (Chromium 124.0.6367.0, 689 source patches). It is an ADT AROS source component, source only, validated in QEMU; no license file. Whether OpenCode's engine runs on it is not checked. Source: [Terminills aros-web](../../raw/aros/2026-12-06-terminills-aros-web-node.md).
- JavaScript engine: contrib builds SpiderMonkey 128 ESR (`development/libs/mozjs`) as static libraries (`libmozjs128.a`, `libmozjs128-rust.a`), with the x86_64 JIT in one 140 MB block allocated at start, no WebAssembly, no Intl/ICU and no shell; it needs the Rust crosstool. It is an engine only: no Node-style file, process or socket API, and no TypeScript compiler. NodeAmiga (Aminet, 0.28.0) is a Node-inspired interpreter for classic Amiga, MorphOS and AmigaOS 4, with no AROS build. Source: [JavaScript on AROS](../../raw/aros/2026-12-06-javascript-on-aros.md).

## See Also

- [AROS Rust toolchain](aros-rust-toolchain.md)
- [AROS core Zune and libs](aros-core-zune-and-libs.md)
- [Porting strategy](../port/porting-strategy.md)
- [Packaging a Program for AROS Contrib](contrib-packaging.md)
