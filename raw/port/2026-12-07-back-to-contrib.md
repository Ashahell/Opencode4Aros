# Back to contrib: reply to the review, ports#28 closed

> Source: project work log (this session); https://github.com/aros-development-team/contrib/pull/97#issuecomment-7474303527; https://github.com/aros-development-team/ports/pull/28
> Collected: 2026-12-07
> Published: 2026-12-07

- Owner, 2026-12-07: "draft a reply to Kalamatee, but if he wants it in contrib it should go to contrib."
- Reply posted on contrib#97 (issuecomment-7474303527). It agrees there is no upstream outside AROS and that OpenCode goes to contrib, and it commits to:
  - the sources in the tree (`ocore/`, `app/`, `worker/` under `Networking/Apps/OpenCode/`, `ocore/gen` committed), with no `%fetch`;
  - `catalogs/` with its own `mmakefile.src` after AiRcOS, `subdir=` empty, `strings.h` made by `%build_catalogs`;
  - ocore as a `%build_linklib` with `uselibs=ocore`;
  - dropping the x86_64 gate and `OC_UPDATE_TARGET`, and trying aarch64 and riscv64 builds;
  - for the updater, proposing that the contrib build leaves OCUpdate out and compiles the update check out of OpenCode (asked whether that is acceptable);
  - `(C)` instead of the UTF-8 sign, `%mkdirs_q` and `$(Q)`, icons, and asking whether to keep docgen.py or put the generated guide in tree;
  - a new contrib pull request unless reopening #97 is preferred.
- aros-development-team/ports#28 closed with a comment pointing to contrib#97 (state CLOSED).
- Lesson: the review on #97 (2026-12-05) went unread for two days and the pull request was closed against it; read pull request comments and reviews before changing or closing one.
