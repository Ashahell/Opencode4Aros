# Review of contrib#97 by Kalamatee (AROS maintainer)

> Source: https://github.com/aros-development-team/contrib/pull/97#issuecomment-7436740134 (comment by Kalamatee)
> Collected: 2026-12-07
> Published: 2026-12-05

Note (collector): the comment was posted 2026-12-05T10:50:24Z and was not read before the pull request was closed on 2026-12-07 in favour of aros-development-team/ports#28. Original text follows.

## The sources need to live in this repository

The recipe fetches the code from a personal GitHub release. Every `%fetch`
origin in contrib points at a third-party project's own canonical
distribution - curl.se, cairographics.org, downloads.xiph.org, ffmpeg.org,
releases.wildfiregames.com, and the GitHub ones (`icculus/physfs`,
`ivmai/bdwgc`, `jdolan/Objectively`, `skaslev/gl3w`, `lsalzman/enet`) are the
upstream homes of software that exists independently of AROS. There is no
precedent for fetching a contributor's own AROS application this way.

And this is not an external upstream being ported. The tarball has 468
entries, one top-level `Makefile`, no configure/cmake/meson and no other
platform directories, plus `ci/`, `tests/`, `wiki/`, `spikes/`, `parity/`,
`PLAN.md`, `CONTRIBUTING.md`, `.gitignore` and `.gitmodules`. That is a
snapshot of a development repository holding AROS-only code, so there is no
upstream to fetch from - contrib is where it belongs.

As written:

- contrib keeps no copy of what it builds. Retag or delete the asset and every
  tree stops building.
- There is no checksum, so re-uploading a different asset under `v0.8.2`
  silently changes what everybody builds.
- The review surface is inverted: 96 lines in the PR, about 1 MB and 468 files
  of actual contribution that never appear in it.
- Nothing can be fixed here. No `%create_patch` either, so an AROS-side fix
  needs a new upstream release.

For comparison, even genuine upstreams get a durable copy where it matters -
`OPENALREPOSITORIES = cache:// http://openal-soft.org/openal-releases`.

What this should look like: the sources in tree under
`Networking/Apps/OpenCode/` (`ocore/`, `app/`, `worker/`), and
`OPENCODE_VERSION`, `OPENCODE_REPO`, `OPENCODE_ARCHIVE`, `OPENCODE_SRC` and the
`%fetch` all dropped.

## Catalogs belong in a subdirectory, in this repository

`OpenCode.cd`, `deutsch.ct` and `nederlands.ct` are inside the tarball, at
`OpenCode-0.8.2/app/aros/catalogs/`. That puts the translations out of reach of
the translation team - a wording fix would need a new release.

The convention is settled: of the 14 users of `%build_catalogs` in contrib, 11
keep them in a `catalogs/` subdirectory and 3 in `locale/`, each with its own
mmakefile.src and the `.cd`/`.ct` files beside it. `AiRcOS` is the template,
and it is short because it takes the defaults:

```make
CATDIR := $(AROS_CONTRIB)/Networking/Apps/AiRcOS/Catalogs

#MM contrib-networking-apps-aircos-catalogs

%build_catalogs mmake=contrib-networking-apps-aircos-catalogs \
                name=AiRcOS subdir= dir=$(CATDIR)
```

Also, `subdir=.` rather than `subdir=` leaves a literal `/./` in the catalog
path (`$(dir)/deutsch/./OpenCode.catalog`); every other port passes it empty.

## strings.h is generated, into the build directory

`source=` empty switches off the macro's own header generation - the rule is
wrapped in `ifneq (%(source),)`. The default is `source="../strings.h"`, and
that path is relative to where make runs, which is the build directory, not the
source tree. Sources find it because `-iquote $(TOP)/$(CURDIR)` is on every
command line, which is why `AiRcOS/locale.c` can simply say
`#include "strings.h"` with no include path of its own.

So `app/aros/strings.h` in the tarball is generated output carried in the
source, free to drift from `OpenCode.cd` with nothing to catch it. Let
`%build_catalogs` make it and the comment above the rule goes away with it.

## The x86_64 restriction

`# The code is 64-bit only.` sits above a gate that resolves to
`contrib-networking-apps-opencode-x86_64`, which also excludes aarch64 and
riscv64 - both 64-bit. Nothing in the recipe is ISA-specific: the flags, file
lists and libraries are all portable. The one x86_64-shaped thing is
`-DOC_UPDATE_TARGET='"aros-x86_64"'`, which selects which prebuilt the updater
downloads - a packaging fact, not a property of the code. If there is a real
constraint it should be stated and the gate should match it; otherwise the port
should build for every target.

## The updater

`OCUpdate` and `oc_update` fetch the project's own prebuilt binaries, and while
`OC_UPDATE_CHECK=0` turns the check off, the comment documents that `check=1` in
`ENVARC:OpenCode/update` turns it back on. A port that can replace its own
binaries from a third-party URL routes around the distribution that built it.
This is worth agreeing on before another pass, because it does not go away when
the sources move in tree.

## Smaller things

- Line 1 of the copyright carries a UTF-8 copyright sign (bytes C2 A9).
  Please write it `(C)` - these files are ASCII.
- `ocore` is compiled three times, once per `%build_prog`, all 15 files each.
  A `%build_linklib` for ocore plus `uselibs=ocore` is the usual shape and
  saves most of that.
- `location=$(PORTSSOURCEDIR)` drops the archive in the portssources root while
  `destination` uses `$(PORTSDIR)/opencode`; the two halves disagree. Moot once
  the fetch goes.
- The docs rule uses `@$(MKDIR)` and `@$(CP)` rather than `%mkdirs_q` and
  `$(Q)`, so it ignores the tree's verbosity setting.
- No icon is installed - `LICENSE` and `OpenCode.readme` are copied, but there
  is no `.info` for the drawer or the programs.

