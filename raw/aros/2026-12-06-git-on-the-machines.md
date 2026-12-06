# Git on the QEMU lane and the Dell

> Source: project work log (this session)
> Collected: 2026-12-06
> Published: 2026-12-06

- Dell (agent e6320, SYS: = `Arostest:`): `Which git ALL` -> rc=5 (not found). `SYS:Developer/bin` has no file matching `#?git#?`. `List SYS: ALL PAT=#?git#?` (6525 ms) found only headers whose names contain "git" (for example `digit.hpp`, `tagitem.h`); no git program, `git-` helper or libgit.
- QEMU lane image (`build/vm/oc_dh0.img`): `Which git ALL` -> rc=5; the same `List` (1670 ms) found the same kind of headers and no git.
- So neither machine has git installed; the contrib `development/scm/git` package (git 2.55.0) is not in either image.
- Locally there is no git source to build from: `build/aros-ports` holds curl 8.21.0 but no git or libiconv archive; the contrib recipe and `v2.55.0-aros.diff` are in `build/contrib/development/scm/git`. Building it needs the git 2.55.0 source (and libiconv) downloaded.
