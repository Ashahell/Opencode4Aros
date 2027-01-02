# Upstream Tracking: Keeping the AROS Desktop Current

> Sources: [Update and release channels](../opencode/update-and-release-channels.md); [Native Rust client](../opencode/native-rust-client-cli-rs.md); [HTTP API](../opencode/http-api-and-event-stream.md)
> Raw: [release 1.0.1 on the Dell](../../raw/port/2026-12-30-release-1.0.1-on-the-dell.md); [C client inputs](../../raw/opencode/c-client-inputs.md); [update service README](../../raw/opencode/update-service-readme.md); [cli-rs architecture](../../raw/opencode/cli-rs-native-client-architecture.md); [Phase 6 slice 1: updater](../../raw/port/2026-12-04-phase6-updater.md); [Phase 6 slice 2](../../raw/port/2026-12-04-phase6-slice2.md); [Phase 6 first release](../../raw/port/2026-12-04-phase6-first-release.md); [Upstream v2.4.5](../../raw/port/2026-12-05-upstream-v2.4.5.md); [Bound API list](../../raw/port/2026-12-29-bound-api-list.md); [apidiff and open unions](../../raw/port/2026-12-29-apidiff-open-unions.md); [AROS against 2.6.7](../../raw/port/2026-12-29-aros-against-2.6.7.md); [apidiff inline fields](../../raw/port/2026-12-29-apidiff-inline-fields.md); [Reviewed breaks](../../raw/port/2026-12-29-reviewed-breaks.md); [The live test on the Dell](../../raw/port/2026-12-30-live-test-on-the-dell.md); [OpenCode 2.7.0](../../raw/port/2026-12-31-opencode-2.7.0.md); [OpenCode 2.7.0 on the Dell](../../raw/port/2026-12-31-opencode-2.7.0-on-the-dell.md); [apidiff and gen-check against v2.6.0](../../raw/port/2027-01-02-apidiff-v2.6.0.md)
> Updated: 2027-01-02

## Overview

The project requirement — the desktop stays updatable as mainline changes — is solved in two loops: a **build loop** (port CI follows upstream automatically) and a **delivery loop** (the AROS app updates itself from the port's own feed). The protocol is the only coupling point, so the loops key off `packages/protocol` and `packages/schema` diffs.

## Build loop (CI, Linux)

1. Trigger: new upstream tag, or nightly poll of `opencode.ai/update/api/latest/cli`; optional `dev` channel on every mainline commit.
2. Vendor upstream as a git submodule pinned to the tag; the port keeps patches in `patches/upstream/*.patch` (quilt-style, must apply cleanly).
3. Regenerate: run `tools/ocgen` on upstream `openapi.json` → `gen/oc_*.{h,c}` (see [All-C client design](c-client-design.md)); CI fails if committed generated code differs.
4. API diff report: compare old/new `openapi.json` + schema events; classify additive vs breaking; breaking changes open an issue and block auto-release.
5. Cross-build with AROS toolchain container (x86_64-aros-gcc only, SDK pinned by absolute path; audit `mov %rax,%r12` count = 0).
6. Test: replay recorded server sessions (captured with upstream `http-recorder`) through `ocore-c` built for Linux and for hosted AROS; port upstream cli-rs store/event test cases to C; boot hosted AROS or QEMU, run the app headless against a live `opencode serve` of the same tag.
7. Package `.lha` + manifest (version, SHA-512, size, date, min host version), sign with Ed25519, publish to the port's channel (`dev`, `beta`, `stable`).

> **Status: Outdated (2026-12-04)** — as built, steps 1 to 5 and 7 are `ci/upstream.sh`. A daily systemd user timer on the build machine runs it (`ci/upstream-cron.sh`), not a hosted bot. It compares the pinned tag with the newest upstream tag, runs apidiff (and stops on a broken bound operation or event), moves the submodule, then runs make gen, gen-check, test, test-live, aros and aros-dell. With `--release` it signs a dev release through `ci/release.sh`. It neither commits nor publishes, and `patches/upstream/` is not used. See [Phase 6 Updater](phase6-updater.md).

- As run (2026-12-05): the daily job found v2.4.5 (15 additive, 0 breaking, 0 bound) and stopped only on the store test's fixed case count (224; the v2.4.5 fixtures have 226, with 0 differences). After the owner's OK, `ci/upstream.sh v2.4.5` passed with the count at 226: tests, test-live (against a 2.4.4 server) and both gates (`r12=0, libpthread absent`). The check now wants at least 224 cases, so new upstream cases pass and only dropped cases (or a fixture that did not load) stop the job.

### Which API counts as used by the client

`tools/apidiff/bound.txt` lists the operations and events the client uses; only a breaking change that reaches one of them stops the loop. Until 2026-12-29 it was kept by hand and had 28 entries. It now has 134 entries (60 operations, 74 events), and `tools/apidiff/boundcheck.py`, part of `make test`, fails when a client source uses one that is missing.

- **New request or event in the client:** add it to `bound.txt`. If a path has another method the client never sends, that operation goes in `NOT_USED` in `boundcheck.py`, with a reason.
- **Limit:** the check cannot see which method a path is used with, so it does not notice when the client starts to use an operation in `NOT_USED`.
- **Evidence:** the requests `test_app` sends to a 2.6.7 server are all on the list, apart from one the test sends for itself.
- **What `apidiff.py` compares (since 2026-12-29):** every field at any depth, and an operation's inline parameters, body and responses. A new name in a field that accepts any string is no break. It does not know which side sends a field, so it takes the careful view. In a test with 6528 deliberate breaks in the API the client uses, all were reported.
- **v2.4.5 to v2.6.7:** 143 additive, 14 breaking, 2 bound. The 2 are removed experimental settings in `Config.InfoEncoded` (`google_ai_plan`, `mcp_skills`), which no client source mentions, so they are harmless.
- **Reviewed breaks:** `tools/apidiff/reviewed.txt` lists breaks found harmless, each for one exact tag and with a reason. `ci/upstream.sh` does not stop on them, and the report still shows them. Check the client sources before adding one. With the 2 entries for v2.6.7, `ci/upstream.sh v2.6.7 --check` passes (0 bound, 2 reviewed).
- **2.6.7 on AROS (2026-12-29):** the app, the live test (129 checks), ARexx, a 60 s soak and the worker pass on ABIv1 in QEMU against a 2.6.7 server, so `OC_HOST_MAX` went from 2.5.0 to 2.7.0 (max excluded). On the Dell the live test passed on 2026-12-30 (129 of 129), and so did the app over ARexx with release 1.0.1 ([record](../../raw/port/2026-12-30-release-1.0.1-on-the-dell.md)); the soak and new worker tasks have not run there. The QEMU run found that a queued prompt's files were missing from the app's copy of the message; fixed in `oc_store.c`. 2.7.0 was compared and tested on 2026-12-31, see below.
- **2.7.0 (2026-12-31):** the live tests pass on Linux, and the app, a real undo and the worker pass on both AROS targets in QEMU against a real 2.7.0 server, so `OC_HOST_MAX` went from 2.7.0 to 2.8.0 (max excluded). The same day a real undo, the app window and the worker passed on the Dell against 2.7.0; `test_app` has not run there ([review and tests](../../raw/port/2026-12-31-opencode-2.7.0.md), [Dell](../../raw/port/2026-12-31-opencode-2.7.0-on-the-dell.md)).
  - API from v2.4.5: 145 additive, 17 breaking, 4 bound. The 4 are removed experimental settings no client source reads; they are in `reviewed.txt`. The machine link did not change.
  - The review found one fault that 1.0.3 has with 2.6.7 too: after a confirmed undo, a waiting message whose id sorts before the undo point stayed in the app. The store now reads the waiting list again, as upstream does. `tests/live/test_undo.c` covers it.
  - Known and left: with side threads switched on (off by default) the app would probably list them as normal sessions, and a project whose id 2.7.0 changes may have to be picked again. Both are from reading the source.
- **Store fixtures:** the store test uses 2.7.0's cases, kept in `tests/fixtures/store/`, while the submodule stays at v2.4.5. With the 2.4.5 cases 3 differ, all from the undo rule. When the submodule moves to v2.7.0 or later, point `FOLDS` in the `Makefile` back at it.

## Delivery loop (on AROS)

- `OpenCode` checks the port feed at start and daily; shows release notes; downloads via the core HTTP stack; verifies SHA-512 + signature; unpacks to `OpenCode:Update/`; a tiny launcher swaps directories on next start (running binaries/libraries stay resident — never hot-swap a `.library`).
> **Status: Outdated (2026-12-04)** — as built, the app downloads with curl on its own task, unpacks a stored LHA into `Update/` inside the program's folder (not `OpenCode:Update/`), and `OCUpdate APPLY WAIT RUN` swaps the files after the app quits; there is no separate launcher, and the previous files stay in `Previous/` for `OCUpdate ROLLBACK`. Packaging and signing are `ci/release.sh`; feeds live on GitHub Releases. See [Phase 6 Updater](phase6-updater.md).

- Host compatibility: on connect, read server version; if it is outside the range of the build, tell the user which side to update.
  - As built (2026-12-04): the version comes from `GET /api/info`. The range is `OC_HOST_MIN`/`OC_HOST_MAX` in `app/oc_version.h`, with max excluded. For an older server the app says to update OpenCode on the host; for a newer one it warns that some parts may not work and points to its own update check (`MSG_HOST_OLD`, `MSG_HOST_NEW`). It connects in both cases. An update that needs a newer host is not offered.

## See Also

- [Porting strategy](porting-strategy.md)
- [Phase 6 Updater and Release Pipeline](phase6-updater.md)

- **v2.6.0 (2027-01-02):** apidiff from v2.4.5: 152 additive, 14 breaking, 2 bound — the same 2 removed experimental settings in `Config.InfoEncoded` (`google_ai_plan`, `mcp_skills`), reviewed harmless and now listed for v2.6.0 in `reviewed.txt`, so apidiff exits 0. Generating from the v2.6.0 spec removes no operation or schema (12 operations added) and leaves the mini-spec golden unchanged, so a bump is safe on API grounds; the pin was not moved and no server test against 2.6.0 was run. Its Desktop/Web changes (Rune, Psychoscript plugins, cookie-free pairing) do not reach the Zune client. See [apidiff and gen-check against v2.6.0](../../raw/port/2027-01-02-apidiff-v2.6.0.md).
