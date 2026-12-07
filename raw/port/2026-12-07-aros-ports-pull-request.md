# OpenCode moves from AROS Contrib to AROS Ports

> Source: project work log (this session); https://github.com/aros-development-team/ports; https://github.com/aros-development-team/ports/pull/28; https://github.com/aros-development-team/contrib/pull/97
> Collected: 2026-12-07
> Published: 2026-12-07

## Decision

- Owner, 2026-12-07: "We made an error a few days ago. This work should go to AROS ports upstream, since it's a port. so aros contrib is the incorrect destination."
- aros-development-team has a separate repository `ports`, described as "ports pulled from external locations that can be built inside the AROS build system". `contrib` is described as "ports and miscellaneous components contributed to AROS, but not strictly part of AROS."

## The Ports tree

- Top level: `archive audio devel emulation filetool game graphics library network office print scientific shell text video`, each with a `mmakefile` such as `#MM- ports : ports-network`. Default branch `master`.
- A port is `<category>/<name>/` with `mmakefile.src`, `README.md`, usually `LEGAL` (licence and `origin:`), an `icons/` folder, patches named `<name>-<version>-aros.diff`, and for some a `SHA256SUMS` of the fetched archives. Targets are `ports-<category>-<name>`; `network/freerdp` hooks in with `#MM- ports-network : ports-network-freerdp`, and `text/annotate` with a per-CPU metatarget.
- Recipes still `include $(SRCDIR)/config/aros-contrib.cfg`, install into `$(AROS_CONTRIB)/...` and may depend on Contrib targets (freerdp on `contrib-openssl`). freerdp's README: "Place this Ports tree at `ports` and current Contrib at `contrib` in an ADT source tree."
- freerdp ships a prebuilt `icons/RemoteDesktop.info` and copies it with `$(CP) $(SRCDIR)/$(CURDIR)/icons/...`; annotate builds its icon with `%build_icons` from `Annotate.info.src` and a PNG.
- Recent pull requests (#20 to #27) are merged; #26 is open.

## The OpenCode port

- `dist/contrib/Networking/Apps/OpenCode/mmakefile.src` moved to `dist/ports/network/opencode/mmakefile.src`; targets renamed `contrib-networking-apps-opencode*` to `ports-network-opencode*`, hooked in with `#MM- ports-network : ports-network-opencode-$(AROS_TARGET_CPU)` (x86_64 only). Install folder unchanged: `$(AROS_CONTRIB)/Networking/Apps/OpenCode`.
- Added: `README.md`, `LEGAL` (MIT, origin https://github.com/Ashahell/Opencode4Aros), `SHA256SUMS` (`777535d9b4ba205474715a84a657eaa4178ce59003f1eeac3796059ce8e1ede7  OpenCode-1.0.0-src.tar.gz`), prebuilt icons (OpenCode, OCUpdate, OpenCode.guide, ocworker-autostart, drawer). The docs step now also installs README.md, ocworker-autostart, the icons and the drawer icon `Networking/Apps/OpenCode.info`.
- `dist/contrib/OpenCode.readme` stays in the project tree, because the 1.0.0 source archive's recipe copies it from that path.
- Test: the Ports clone (head 6b2952e) copied to `build/aros-core/ports`, the old contrib copy of the recipe moved out of the tree, `make -j8 ports-network-opencode` in build/aros-pc: `rc=0`; the log shows ports-network-opencode-fetch, -app, -ocworker, -ocupdate and -docs; with the old catalogs deleted, a rerun rebuilt both (4368 and 4236 bytes). Installed: OpenCode 11235712 bytes, ocworker 10960600, OCUpdate 10942040, OpenCode.guide 13772, the icons, README.md, LICENSE, OpenCode.readme, ocworker-autostart.
- Fork `Ashahell/ports`, branch `network-opencode`, commit b3098f1 "network/opencode: add OpenCode for AROS 1.0.0". Pull request aros-development-team/ports#28 opened (OPEN).
- aros-development-team/contrib#97 closed with a comment pointing to ports#28 (state CLOSED).
