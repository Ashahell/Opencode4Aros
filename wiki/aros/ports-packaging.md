# Packaging a Program for AROS Ports

> Sources: project work log, 2026-12-07; aros-development-team/ports, 2026-12-07
> Raw: [OpenCode moves from AROS Contrib to AROS Ports](../../raw/port/2026-12-07-aros-ports-pull-request.md)
> Updated: 2026-12-07

## Overview

Software ported from outside AROS goes to the AROS Ports tree (aros-development-team/ports, "ports pulled from external locations that can be built inside the AROS build system"), not to Contrib. OpenCode for AROS is a port, so its recipe now lives in Ports as `network/opencode` (pull request aros-development-team/ports#28). The earlier Contrib pull request (#97) was the wrong destination and is closed. The recipe mechanics are the same as in Contrib; see [Packaging a Program for AROS Contrib](contrib-packaging.md).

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
- Fork `Ashahell/ports`, branch `network-opencode`, commit b3098f1; pull request ports#28 is open.

## See Also

- [Packaging a Program for AROS Contrib](contrib-packaging.md)
- [AROS-contrib Components](aros-contrib-components.md)
- [Phase 6 Updater and Release Pipeline](../port/phase6-updater.md)
