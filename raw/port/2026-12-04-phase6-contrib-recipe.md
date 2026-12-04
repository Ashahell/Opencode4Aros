# Phase 6: an AROS contrib recipe for OpenCode

> Source: project work log (this repository): dist/contrib/Networking/Apps/OpenCode/mmakefile.src, dist/contrib/OpenCode.readme, ocore/src/oc_update.c, ocore/include/oc_update.h, tools/catcomp.py, app/aros/catalogs/*.ct, ci/release.sh, app/oc_version.h, dist/notes/0.8.2.md; aros-development-team/contrib (shallow clone, commit cda71d6f); AROS config/make.tmpl (fetch, build_catalogs); AROS tools/flexcat
> Collected: 2026-12-04
> Published: 2026-12-04

## Decision

- Asked where 0.8.1 should go (Aminet, AROS Archives, or skip), the owner answered "AROS contrib". The owner approved a shallow clone of aros-development-team/contrib ("Yes, shallow clone"). Opening a pull request upstream needs a separate OK.
- `git clone --depth 1` into `build/contrib`: head `cda71d6f SDL2: install an SDL2Config.cmake in the SDK`, 378M.

## How contrib builds programs (read from the clone and AROS config/make.tmpl)

- A program's directory holds an `mmakefile.src` that includes `$(SRCDIR)/config/aros-contrib.cfg` and hangs its metatarget on a parent one with `#MM-` lines (Networking/Apps uses `contrib-networking-apps`).
- `%fetch` downloads an archive (`archive_origins`, `archive`, `suffixes`) into `location` and unpacks it into `destination`; `libpcap` uses it with `$(PORTSDIR)` and then builds the unpacked files with mmake's own macros.
- `scalos/Modules/Updater.MUI` links curl with `uselibs="curl ssl crypto z zstd brotlidec brotlicommon $(UPDATER_ATOMIC_LIBS)"` and depends on `contrib-curl`. jansson is `development-jansson` (2.14.1). curl is built with `LIBS="-lmiami -lnet"`.
- `%build_catalogs` runs FlexCat on `<description>.cd` and each `<language>.ct` into `<dir>/<language>/<subdir>/<name>.catalog`; it accepts FlexCat return codes below 10. The language list comes from a wildcard unless `catalogs=` is given.
- `aros_nowarn_flags` in AROS configure.in includes `NOWARN_POINTER_SIGN`.

## The recipe

- `dist/contrib/Networking/Apps/OpenCode/mmakefile.src` (to be copied to contrib's `Networking/Apps/OpenCode`):
  - Builds only for x86_64 (`contrib-networking-apps-opencode-$(AROS_TARGET_CPU)`).
  - `%fetch` of `OpenCode-$(OPENCODE_VERSION)-src.tar.gz` from the project's GitHub release `v$(OPENCODE_VERSION)`; `OPENCODE_VERSION := 0.8.2`.
  - Three `%build_prog` programs, OpenCode, ocworker and OCUpdate, each from its own files plus the libocore sources and `ocore/gen`, with separate object folders, linked with `curl ssl crypto z zstd brotlidec brotlicommon jansson miami net` (the app adds `iffparse locale`), after `contrib-curl` and `development-jansson`.
  - `-DOC_UPDATE_CHECK=0 -DOC_UPDATE_TARGET='"aros-x86_64"'`.
  - `%build_catalogs` for deutsch and nederlands into the program's `Catalogs` drawer; `app/aros/strings.h` comes from the source.
  - Installs into `$(AROS_CONTRIB)/Networking/Apps/OpenCode` with `LICENSE` and `dist/contrib/OpenCode.readme`.
- `ci/release.sh` now writes `OpenCode-<V>-src.tar.gz` (`git archive --prefix=OpenCode-<V>/ HEAD`, without submodules) and uploads it to release `v<V>` with `--publish`. `ocore/gen` is committed, so the archive needs no upstream checkout.

## Updates in a contrib build

- `oc_update_cfg_load()` now sets `check` to `OC_UPDATE_CHECK` (1 unless the build defines it). A contrib build passes 0: AROS updates it, and the feed's targets (aros-x86_64, aros-x86_64-dell) may not match the system it was built for. `check=1` in the settings turns the checks on.
- Host check: without the define `check=1 channel=stable`; with `-DOC_UPDATE_CHECK=0` `check=0 channel=stable`.

## Checks without an AROS tree

- The recipe's file lists, flags and libraries, built from `git archive` of the tree with the project's SDK (clang, `ci/aros-env.sh`) and its curl/openssl/jansson, linked OpenCode (12426336 bytes), ocworker and OCUpdate; `ci/aros-gates.sh`: `PASS gates: 3 file(s), r12=0, libpthread absent`.
- AROS's FlexCat (from an AROS core checkout's `tools/flexcat`, built for the host with its unix Makefile in a scratch copy) read OpenCode.cd and both .ct files with return code 5 (warnings: "original string doesn't have a trailing ellipsis" for MSG_CONN_CONNECTING and MSG_CONN_RECONNECTING).
- The .ct files were UTF-8. FlexCat copied the bytes (`\xc3\x84_nderungen` against catcomp's `\xc4_nderungen`), so the umlauts would be wrong on AROS, which reads codeset 0 as ISO-8859-1. Both .ct files are now ISO-8859-1; `tools/catcomp.py` reads UTF-8 and, failing that, ISO-8859-1. catcomp's catalogs are byte-identical to before.
- After the change FlexCat's strings equal catcomp's: deutsch 130 against 140 and nederlands 127 against 140; every string FlexCat leaves out is the same as the English one.
- Not done: building the recipe inside an AROS build tree with mmake.

## Version 0.8.2

- `OC_APP_VERSION "0.8.2"`; `dist/notes/0.8.2.md`. Not released.
- Host: 0 FAIL lines in `make test`; tools tests OK; `make test-live`: `PASS app: 131 checks, 0 failure(s)`. Both gates: `PASS gates: 23 file(s), r12=0, libpthread absent`.
