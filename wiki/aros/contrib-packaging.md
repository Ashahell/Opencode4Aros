# Packaging a Program for AROS Contrib

> Sources: Kalamatee (contrib#97 review), 2026-12-05; project work log, 2026-12-04; 2026-12-05
> Raw: [Back to contrib: reply to the review, ports#28 closed](../../raw/port/2026-12-07-back-to-contrib.md); [Review of contrib#97 by Kalamatee](../../raw/port/2026-12-05-contrib-97-maintainer-review.md); [OpenCode moves from AROS Contrib to AROS Ports](../../raw/port/2026-12-07-aros-ports-pull-request.md); [Phase 6: an AROS contrib recipe for OpenCode](../../raw/port/2026-12-04-phase6-contrib-recipe.md); [The contrib recipe built in an AROS tree](../../raw/port/2026-12-05-contrib-recipe-aros-build.md); [Starting without a TCP/IP stack](../../raw/port/2026-12-05-start-without-tcpip.md); [Release 1.0.0: GitHub, the contrib pull request and the Dell](../../raw/port/2026-12-07-release-1.0.0-contrib-dell.md); [aros-mcp f5a7252: the fixes retested on the QEMU lane](../../raw/aros/2026-12-08-aros-mcp-f5a7252-fixes-retest.md); [Catalog names german/dutch, and request bodies wiped in oc_net](../../raw/port/2026-12-08-catalog-names-and-request-wipe.md)
> Updated: 2026-12-08

## Overview

AROS contrib (aros-development-team/contrib) builds third-party programs with the AROS build system. OpenCode's recipe is `dist/contrib/Networking/Apps/OpenCode/mmakefile.src`: it fetches the release's source archive and builds the three programs with mmake's macros against contrib's own curl, openssl and jansson.

> **Status: Outdated** (2026-12-07)
> Contrib was the wrong destination: OpenCode is a port, so the owner moved it to the AROS Ports tree. Contrib pull request 97 is closed; the recipe is now `network/opencode` in aros-development-team/ports#28. See [Packaging a Program for AROS Ports](ports-packaging.md).

> **Status: Outdated** (2026-12-07, later)
> Reversed the same day: the maintainer's review of #97 asks for contrib with the sources in tree, and the owner chose contrib; ports#28 is closed. See [Packaging a Program for AROS Ports](ports-packaging.md).

## How a contrib recipe is put together

- The `mmakefile.src` includes `$(SRCDIR)/config/aros-contrib.cfg` and hangs its metatarget on a parent one with `#MM-` lines (Networking/Apps: `contrib-networking-apps`). A per-CPU metatarget (`...-$(AROS_TARGET_CPU)`, with only `...-x86_64` defined) limits a 64-bit-only program to x86_64.
- `%fetch` downloads an archive into `location` and unpacks it into `destination` (`$(PORTSDIR)/...`); the unpacked files are then built with `%build_prog`, as `libpcap` does.
- Libraries: `uselibs="curl ssl crypto z zstd brotlidec brotlicommon ..."` (as in `scalos/Modules/Updater.MUI`), after the metatargets `contrib-curl` and `development-jansson`. curl itself is built with `-lmiami -lnet`.
- Each program gets its own `objdir` when several programs share source files.
- `%build_catalogs` runs FlexCat on the `.cd` and each `.ct`; return codes below 10 (warnings) pass. With sources that only exist after the fetch, give `catalogs=` explicitly: the default list is a wildcard read before the fetch.

- A maintainer review of #97 (Kalamatee, 2026-12-05) asked for the sources in the tree instead of a `%fetch`, catalogs in a `catalogs/` subdirectory with a generated `strings.h`, and several smaller fixes; see [Packaging a Program for AROS Ports](ports-packaging.md) for the list. On 2026-12-07 the owner chose contrib after all; the reply on #97 accepts the review, plans the sources in tree and asks whether a contrib build without OCUpdate is acceptable. A new contrib pull request is next (or #97 reopened).

## FlexCat and codesets

- FlexCat copies the `.ct` bytes into the catalog; the AROS rule passes no `CODESET`. With `## codeset 0` the `.ct` files must therefore be ISO-8859-1: UTF-8 files give wrong umlauts on AROS.
- OpenCode's `.ct` files are ISO-8859-1 now, and `tools/catcomp.py` reads either encoding. FlexCat's catalogs then hold the same strings as catcomp's; FlexCat leaves out strings identical to the English ones.

## OpenCode's recipe

| Part | Choice |
|---|---|
| Source | `OpenCode-<V>-src.tar.gz` on GitHub release `v<V>` (`ci/release.sh`, `git archive`; `ocore/gen` is committed) |
| Programs | OpenCode, ocworker, OCUpdate, each with the libocore sources |
| Catalogs | deutsch, nederlands, in the program's `Catalogs` drawer (renamed german, dutch on 2026-12-08: see the status notes below) |
| Updates | `-DOC_UPDATE_CHECK=0`: AROS updates the program; `check=1` in the settings turns checks on |
| Install | `$(AROS_CONTRIB)/Networking/Apps/OpenCode`, with LICENSE and a readme |

> **Status: Disputed**
> The catalog drawers are named `deutsch` and `nederlands`, but AROS's language names are `german` and `dutch` (`german.language`, `Locale/Catalogs/german`). With Locale prefs set to German the catalog is not found; the German tests passed `LANG=deutsch`. Reported by CoolCat on 2026-12-07 and confirmed in the AROS tree; see [aros-mcp](aros-mcp.md).

> **Status: Outdated** (2026-12-08)
> Wrong: locale.library tries the native name (`deutsch`) and then the on-disk name (`german`), and the old folders loaded from German Locale prefs on the lane. The catalogs are now `german` and `dutch` anyway, as AROS names its own; contrib's `catalogs=` should list `german dutch`.

- Checked without an AROS tree: the recipe's file lists and flags link all three programs with the project SDK and pass the gates; AROS's FlexCat, built for the host, compiles the catalogs.
- Built in an AROS tree (AROS f4ce436d with contrib cda71d6f, pc-x86_64, gcc 10.5.0): OpenCode, ocworker, OCUpdate and both catalogs, with no gcc warnings; `$VER: OpenCode 0.8.2 (04.12.2026)`.
- The programs link libpthread through contrib's curl. The project's own builds forbid it because older systems' stdc.library lacks `__stdc_set_taskexit`; a contrib build ships with the stdc.library of the same AROS build.
- Run on AROS built from the same tree (ISO in QEMU, AROSTCP started by hand): OCUpdate STATUS worked; OpenCode printed `PASS desktop: connected, 200 sessions, ...` with `lang deutsch: _Neue Sitzung` (the FlexCat catalog, umlauts as ISO-8859-1). libpthread caused no problem there.
- 0.8.2 (the recipe's version) is released with its source archive (2026-12-05, dev channel). The recipe, without `miami net`, builds from the published archive (`PASS gates: 3 file(s), r12=0, libpthread absent`); a local branch `networking-apps-opencode` in the contrib clone holds it. Pull request opened 2026-12-05: https://github.com/aros-development-team/contrib/pull/97 (from the fork `Ashahell/contrib`), waiting for review.

### 1.0.0 (2026-12-07)

- The recipe moved to 1.0.0. Its first build failed to link OpenCode (`U oc_crash_install`, `U oc_crash_task`): `OCORE_FILES` lacked `oc_aros_crash`, which the project's Makefile gained in Phase 7. The recipe's file lists must follow the Makefile's; a rebuild of the recipe in the AROS tree is the check.
- The docs step now runs `$(PYTHON) $(OPENCODE_SRC)/tools/docgen.py` (the AROS build needs Python anyway) to install `OpenCode.guide`.
- Build in the AROS tree: `rc=0`, `$VER: OpenCode 1.0.0 (07.12.2026)`, `@$VER: OpenCode.guide 1.0.0 (07.12.2026)`. Commit b9295f00 on the fork branch; pull request 97 retitled "Networking/Apps/OpenCode: add OpenCode for AROS 1.0.0", still open.

> **Status: Outdated** (2026-12-07)
> Contrib was the wrong destination: OpenCode is a port, so the owner moved it to the AROS Ports tree. Contrib pull request 97 is closed; the recipe is now `network/opencode` in aros-development-team/ports#28. See [Packaging a Program for AROS Ports](ports-packaging.md).

> **Status: Outdated** (2026-12-07, later)
> Reversed the same day: the maintainer's review of #97 asks for contrib with the sources in tree, and the owner chose contrib; ports#28 is closed. See [Packaging a Program for AROS Ports](ports-packaging.md).

## A TCP/IP stack is needed at start

AROS net.lib's autoinit (`_STI_200_openSockets`) opens bsdsocket.library when a program starts, if the program references `SocketBase`. All OpenCode builds link it, so without a running stack each program shows "Unable to open bsdsocket.library version 4 or later" and waits. A boot ISO starts no stack. To start AROSTCP from RAM:, copy the whole `SYS:System/Network/AROSTCP` folder (it loads `inet.prot` and other modules from `Libs` beside the program) and `Run >NIL:` it; `Run >DEBUG:` fails with "filesystem action type unknown".

> **Status: Outdated (2026-12-05)** — the OpenCode programs no longer link net.lib. They define `SocketBase` themselves (OpenSSL refers to it), open it at start only when a stack runs, and check `oc_net_up()` before each transfer. Without a stack they start and report "no TCP/IP stack is running (start it in Prefs/Network)"; once AROSTCP runs, the app connects. Any program that references `SocketBase` and links `-lnet` still gets net.lib's requester; linking without `-lnet`, `strerror` and `getpid` come from `libposixc.a`.

## Building one contrib package without the whole of AROS

`make <metatarget>` builds only what the metatargets name. A nightly builds the core first; one package alone needs the pieces the core would have made:

| Missing | Target |
|---|---|
| a module's link library (`-lstdc`, `-lmuimaster`, ...) | `linklibs-<module>` (zlib: `linklibs-z1`; there is no `linklibs-bsdsocket`) |
| `-latomic` (gcc) | `linklibs-libatomic` |
| application.library headers | `workbench-libs-application-includes` (also needed in the recipe: `includes` does not make them) |
| `ENVARC:SYS/Packages` (curl's install step) | the folder, made by a core build |

## See Also

- [Packaging a Program for AROS Ports](ports-packaging.md)
- [AROS-contrib Components](aros-contrib-components.md)
- [Phase 6 Updater and Release Pipeline](../port/phase6-updater.md)
- [LHA Archives for AROS](lha-archives.md)
- [bsdsocket.library and the TCP/IP Stack on AROS](bsdsocket-and-tcpip-stack.md)
