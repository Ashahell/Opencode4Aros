# Packaging a Program for AROS Contrib

> Sources: project work log, 2026-12-04
> Raw: [Phase 6: an AROS contrib recipe for OpenCode](../../raw/port/2026-12-04-phase6-contrib-recipe.md)
> Updated: 2026-12-04

## Overview

AROS contrib (aros-development-team/contrib) builds third-party programs with the AROS build system. OpenCode's recipe is `dist/contrib/Networking/Apps/OpenCode/mmakefile.src`: it fetches the release's source archive and builds the three programs with mmake's macros against contrib's own curl, openssl and jansson.

## How a contrib recipe is put together

- The `mmakefile.src` includes `$(SRCDIR)/config/aros-contrib.cfg` and hangs its metatarget on a parent one with `#MM-` lines (Networking/Apps: `contrib-networking-apps`). A per-CPU metatarget (`...-$(AROS_TARGET_CPU)`, with only `...-x86_64` defined) limits a 64-bit-only program to x86_64.
- `%fetch` downloads an archive into `location` and unpacks it into `destination` (`$(PORTSDIR)/...`); the unpacked files are then built with `%build_prog`, as `libpcap` does.
- Libraries: `uselibs="curl ssl crypto z zstd brotlidec brotlicommon ..."` (as in `scalos/Modules/Updater.MUI`), after the metatargets `contrib-curl` and `development-jansson`. curl itself is built with `-lmiami -lnet`.
- Each program gets its own `objdir` when several programs share source files.
- `%build_catalogs` runs FlexCat on the `.cd` and each `.ct`; return codes below 10 (warnings) pass. With sources that only exist after the fetch, give `catalogs=` explicitly: the default list is a wildcard read before the fetch.

## FlexCat and codesets

- FlexCat copies the `.ct` bytes into the catalog; the AROS rule passes no `CODESET`. With `## codeset 0` the `.ct` files must therefore be ISO-8859-1: UTF-8 files give wrong umlauts on AROS.
- OpenCode's `.ct` files are ISO-8859-1 now, and `tools/catcomp.py` reads either encoding. FlexCat's catalogs then hold the same strings as catcomp's; FlexCat leaves out strings identical to the English ones.

## OpenCode's recipe

| Part | Choice |
|---|---|
| Source | `OpenCode-<V>-src.tar.gz` on GitHub release `v<V>` (`ci/release.sh`, `git archive`; `ocore/gen` is committed) |
| Programs | OpenCode, ocworker, OCUpdate, each with the libocore sources |
| Catalogs | deutsch, nederlands, in the program's `Catalogs` drawer |
| Updates | `-DOC_UPDATE_CHECK=0`: AROS updates the program; `check=1` in the settings turns checks on |
| Install | `$(AROS_CONTRIB)/Networking/Apps/OpenCode`, with LICENSE and a readme |

- Checked without an AROS tree: the recipe's file lists and flags link all three programs with the project SDK and pass the gates; AROS's FlexCat, built for the host, compiles the catalogs.
- Still to do: a build inside an AROS tree with mmake, release 0.8.2 (the recipe's version) with its source archive, and the pull request to contrib (each needs the owner's OK).

## See Also

- [AROS-contrib Components](aros-contrib-components.md)
- [Phase 6 Updater and Release Pipeline](../port/phase6-updater.md)
- [LHA Archives for AROS](lha-archives.md)
