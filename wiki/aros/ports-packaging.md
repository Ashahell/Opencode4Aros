# Packaging a Program for AROS Ports

> Sources: Kalamatee (contrib#97 review), 2026-12-05; project work log, 2026-12-07; aros-development-team/ports, 2026-12-07
> Raw: [Back to contrib: reply to the review, ports#28 closed](../../raw/port/2026-12-07-back-to-contrib.md); [Review of contrib#97 by Kalamatee](../../raw/port/2026-12-05-contrib-97-maintainer-review.md); [OpenCode moves from AROS Contrib to AROS Ports](../../raw/port/2026-12-07-aros-ports-pull-request.md)
> Updated: 2026-12-07

## Overview

Software ported from outside AROS goes to the AROS Ports tree (aros-development-team/ports, "ports pulled from external locations that can be built inside the AROS build system"), not to Contrib. OpenCode for AROS is a port, so its recipe now lives in Ports as `network/opencode` (pull request aros-development-team/ports#28). The earlier Contrib pull request (#97) was the wrong destination and is closed. The recipe mechanics are the same as in Contrib; see [Packaging a Program for AROS Contrib](contrib-packaging.md).

> **Status: Disputed**
> Where OpenCode belongs. The owner (2026-12-07): it is a port, so AROS Ports, not Contrib. Kalamatee, reviewing contrib#97 on 2026-12-05 (read only after that pull request was closed): there is no upstream outside AROS, the release tarball is "a snapshot of a development repository holding AROS-only code", so "contrib is where it belongs", with the sources in the contrib tree under `Networking/Apps/OpenCode/` and no `%fetch`. Ports holds "ports pulled from external locations". Not settled; ports#28 still fetches the release archive.

> **Status: Outdated** (2026-12-07)
> Settled for contrib: the owner decided that if the maintainer wants it in contrib, it goes to contrib. A reply on contrib#97 accepts the review (sources in tree, no fetch, catalogs/ with a generated strings.h, ocore as a link library, no x86_64 gate, and a contrib build without OCUpdate, proposed for agreement), and ports#28 is closed. The Ports layout below remains a reference only.

## Layout of the Ports tree

- Categories at the top level: `archive audio devel emulation filetool game graphics library network office print scientific shell text video`. Each has a `mmakefile` that adds its metatarget to `ports` (`#MM- ports : ports-network`).
- A port is `<category>/<name>/` with:
  - `mmakefile.src` (still includes `$(SRCDIR)/config/aros-contrib.cfg` and installs under `$(AROS_CONTRIB)`);
  - `README.md` (what it is, how to build, how to use);
  - `LEGAL` (licence and an `origin:` line), in most ports;
  - `icons/`, either prebuilt `.info` files (freerdp) or `%build_icons` from `.info.src` and PNG (annotate);
  - patches as `<name>-<version>-aros.diff`, and in some ports `SHA256SUMS` for the fetched archives.
- Targets are named `ports-<category>-<name>`. Ports may depend on Contrib targets: freerdp on `contrib-openssl`, OpenCode on `contrib-curl` and `development-jansson`. To build, the Ports tree goes at `ports` and Contrib at `contrib` in the AROS source tree.
- The default branch is `master`; contributions come as pull requests from forks.

## OpenCode's port

| Part | Choice |
|---|---|
| Folder | `network/opencode` (project copy: `dist/ports/network/opencode`) |
| Targets | `ports-network-opencode` (app, ocworker, ocupdate, catalogs, docs), hooked in with `#MM- ports-network : ports-network-opencode-$(AROS_TARGET_CPU)`; x86_64 only |
| Source | `OpenCode-1.0.0-src.tar.gz` from the GitHub release, hash in `SHA256SUMS` |
| Install | `$(AROS_CONTRIB)/Networking/Apps/OpenCode` with icons, the drawer icon, `OpenCode.guide`, `README.md`, `LICENSE`, `OpenCode.readme`, `ocworker-autostart` |

- `dist/contrib/OpenCode.readme` stays in the project tree: the recipe copies it from the 1.0.0 source archive by that path.
- Tested in the AROS tree with the Ports clone at `build/aros-core/ports` and the old Contrib copy of the recipe moved out: `make -j8 ports-network-opencode` ends with `rc=0`, and deleting the catalogs shows the port rebuilds them.
- Fork `Ashahell/ports`, branch `network-opencode`, commit b3098f1; pull request ports#28 closed 2026-12-07 in favour of contrib.

## Maintainer review of the Contrib recipe

Kalamatee reviewed contrib#97 on 2026-12-05. The comment went unread until 2026-12-07, after the pull request was closed. Most points apply to the Ports recipe too.

| Point | Review | State in ports#28 |
|---|---|---|
| Source location | No `%fetch` from a contributor's own release; Contrib fetches only from independent upstreams. Put `ocore/`, `app/`, `worker/` in the tree and drop the fetch variables | open: still fetched |
| Durability | Retagging or deleting the asset breaks every tree; even real upstreams get a `cache://` copy | open |
| Checksum | None, so a re-upload silently changes the build | `SHA256SUMS` added |
| Fixes | No `%create_patch`, so an AROS-side fix needs a new release | open |
| Catalogs | `.cd`/`.ct` belong in a `catalogs/` subdirectory with their own `mmakefile.src` (AiRcOS is the template), in reach of the translation team; `subdir=.` gives `/./` in the path | open |
| strings.h | `source=` empty turns off header generation; let `%build_catalogs` make `strings.h` in the build directory instead of shipping a generated copy | open |
| x86_64 gate | Excludes aarch64 and riscv64 too; nothing in the recipe is ISA-specific except `OC_UPDATE_TARGET` | open |
| Updater | A port that can replace its own binaries from a third-party URL "routes around the distribution that built it"; agree on this first | open |
| Copyright line | UTF-8 copyright sign on line 1; write `(C)`, files are ASCII | open |
| ocore | Compiled once per program; use `%build_linklib` and `uselibs=ocore` | open |
| Fetch paths | `location=$(PORTSSOURCEDIR)` and `destination=$(PORTSDIR)/opencode` disagree | open |
| Docs rule | `@$(MKDIR)`/`@$(CP)` ignore the tree's verbosity; use `%mkdirs_q` and `$(Q)` | open |
| Icons | None installed | done: program, guide, script and drawer icons |

Numbers in the review: the tarball had 468 entries; of the 14 users of `%build_catalogs` in Contrib, 11 keep catalogs in `catalogs/` and 3 in `locale/`.

## See Also

- [Packaging a Program for AROS Contrib](contrib-packaging.md)
- [AROS-contrib Components](aros-contrib-components.md)
- [Phase 6 Updater and Release Pipeline](../port/phase6-updater.md)
