# Git on AROS and other Amiga systems

> Source: contrib clone `build/contrib` (aros-development-team/contrib, commit bd0afa84, 2026-12-05); web search 2026-12-06: https://aros.sourceforge.io/documentation/developers/git.php, https://github.com/sba1/simplegit, https://os4.aminet.net/package/dev/misc/sgit, https://www.generationamiga.com/2026/02/15/amigaos-4-development-improves-with-new-git-release/, https://ftp.fau.de/aminet/dev/misc/am-git.readme, https://aminet.net/dev/misc/GitDesktop.readme, https://github.com/billyfish/simplegit/blob/master/build.md
> Collected: 2026-12-06
> Published: Unknown

## AROS contrib

- `development/scm/git/mmakefile.src` (header "Copyright 2016-2026, The AROS Development Team") builds git `GIT_VERSION := 2.55.0` from `https://github.com/git/git/archive`, patched with `v2.55.0-aros.diff` (10850 lines; file dates 2026-07-26 and 2026-07-27).
- Patched files include `abspath.c`, `common-main.c`, `compat/poll/poll.c`, `compat/posix.h`, `config.mak.uname`, `configure.ac`, `git-compat-util.h`, `Makefile`, `refs/iterator.c`, `transport.c`.
- mmake target `contrib-development-git`, part of `contrib-development`; depends on `contrib-libiconv` and `contrib-curl`.
- Options: `--without-tcltk`, `--with-curl`; `NO_RUST="YesPlease"`. Installs under `$(AROS_DEVELOPER)` (prefix `/$(AROS_DIR_DEVELOPER)`), i.e. `Developer:`.
- The 2026-12-02 contrib survey said there was no git in contrib; that was wrong.
- Not yet checked: whether the QEMU lane image or the Dell has git installed, and whether it works there.

## Other Amiga systems (web)

- AmigaOS 4: Git 2.45 port reported February 2026 (generationamiga.com). sgit (SimpleGit), a "very simple git client based on libgit2", version 0.535, AmigaOS 4.0.0 or later (os4.aminet.net, github.com/sba1/simplegit).
- MorphOS: Git 2.16.2 (2018) on Aminet.
- 68k AmigaOS: am-git, native client with clone, commit, push, fetch, pull (ff-only), log, status, branch, checkout, over git smart-HTTP on TCP/TLS (Aminet). GitDesktop and GitFetch are also on Aminet; GitFetch's readme says "None yet" under installation.
- libgit2: an `amigaos4_port` branch in billyfish's fork; no AROS port found.
- AROS developer docs: on AmigaOS "you will need a TCP/IP stack and some Git port installed".
