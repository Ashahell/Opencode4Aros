# Phase 6 Updater and Release Pipeline

> Sources: project work log, 2026-12-04
> Raw: [Dell testing: AROS suite, prompt test, Blood programs](../../raw/port/2027-01-02-dell-testing.md); [release 1.0.5 on the Dell](../../raw/port/2027-01-01-release-1.0.5-on-the-dell.md); [release 1.0.5 published](../../raw/port/2027-01-01-release-1.0.5-published.md); [release 1.0.5 prepared](../../raw/port/2027-01-01-release-1.0.5-prepared.md); [release 1.0.4 published](../../raw/port/2027-01-01-release-1.0.4-published.md); [release 1.0.4 on the Dell](../../raw/port/2027-01-01-release-1.0.4-on-the-dell.md); [release 1.0.4 prepared](../../raw/port/2026-12-31-release-1.0.4-prepared.md); [OpenCode 2.7.0](../../raw/port/2026-12-31-opencode-2.7.0.md); [release 1.0.3 published](../../raw/port/2026-12-31-release-1.0.3-published.md); [release 1.0.3 prepared](../../raw/port/2026-12-31-release-1.0.3-prepared.md); [release 1.0.2 published](../../raw/port/2026-12-30-release-1.0.2-published.md); [release 1.0.2 prepared](../../raw/port/2026-12-30-release-1.0.2-prepared.md); [release 1.0.1 on the Dell](../../raw/port/2026-12-30-release-1.0.1-on-the-dell.md); [release 1.0.1 published](../../raw/port/2026-12-30-release-1.0.1-published.md); [release 1.0.1 prepared](../../raw/port/2026-12-30-release-1.0.1-prepared.md); [aros-x86_64 SDK rebuilt](../../raw/port/2026-12-30-aros-x86_64-sdk-rebuilt.md); [SDK lost, build fixed](../../raw/port/2026-12-23-aros-sdk-lost-and-build-fix.md); [OpenCode moves from AROS Contrib to AROS Ports](../../raw/port/2026-12-07-aros-ports-pull-request.md); [Release 1.0.0: GitHub, the contrib pull request and the Dell](../../raw/port/2026-12-07-release-1.0.0-contrib-dell.md); [Phase 6 slice 1: updater](../../raw/port/2026-12-04-phase6-updater.md); [Phase 6 slice 2: host range, lh5, upstream job, Aminet](../../raw/port/2026-12-04-phase6-slice2.md); [Phase 6: first release and upstream timer](../../raw/port/2026-12-04-phase6-first-release.md); [Phase 6: an AROS contrib recipe](../../raw/port/2026-12-04-phase6-contrib-recipe.md); [The contrib recipe built in an AROS tree](../../raw/port/2026-12-05-contrib-recipe-aros-build.md); [Starting without a TCP/IP stack](../../raw/port/2026-12-05-start-without-tcpip.md); [Upstream v2.4.5](../../raw/port/2026-12-05-upstream-v2.4.5.md)
> Updated: 2027-01-01

## Overview

OpenCode on AROS updates itself from a signed feed on GitHub Releases. The app checks at start and once a day, asks before downloading, checks the archive, and installs it when it restarts. `OCUpdate` does the same from the shell and can roll back. `ci/release.sh` builds, tests, packages and signs a release. It publishes to GitHub only with `--publish`. `ci/upstream.sh` follows a new upstream tag, and `ci/aminet.sh` makes the Aminet packages.

## Decisions

- Hosting: GitHub Releases. Signing key: a local file, mode 600, at `~/.config/opencode-aros/release-ed25519.key`. It is never in the repository.
- The app holds the public key (`app/update_key.h`). The feed signature and the archive's SHA-512 are what is trusted; HTTPS is not needed for safety. A `cacert.pem` still ships for GitHub's HTTPS.
- One feed per channel (stable, beta, dev) and target:
  - `aros-x86_64` is the `make aros` build;
  - `aros-x86_64-dell` is the `make aros-dell` build.
  - Each feed is signed with its channel and target, so it cannot be replayed on another channel.

## Pieces

| Piece | What it does |
|---|---|
| `ocore/src/oc_update.c` | feed parse and verify, version compare, SHA-512, curl download, stored-LHA unpack, apply, rollback, settings |
| `app/ocupdate.c` (`OCUpdate`) | `STATUS`, `CHECK`, `FETCH`, `APPLY [WAIT] [RUN]`, `ROLLBACK`; `DIR=`, `FEED=`, `CHANNEL=`, `CA=` |
| `app/aros/opencode.c` | check at start and daily on its own task; requesters; menu "Check for updates..."; installs a ready update before opening anything |
| `tools/release/ocrelease.py` | keygen, pubkey header, package, feed, verify |
| `tools/lha/mklha.py --tree --lh5` | the archive: LHA (-lh5-), every file under `OpenCode/` |
| `tools/lha/lh5enc.c` | the -lh5- encoder (host tool, built by mklha.py) |
| `ci/release.sh` | `VERSION [CHANNEL] [--publish]` and `promote VERSION CHANNEL [--publish]` |
| `ci/upstream.sh` | report the newest upstream tag; `TAG --check`; `TAG [--release]` |
| `ci/aminet.sh` | `VERSION`: Aminet `.lha` and `.readme` per target, from `dist/aminet/OpenCode.readme.in` |

## Feed and install folder

- Feed fields: channel, target, version, upstream_version, host_min, host_max, url, sha512, size, date, notes and sig.
  - The signed bytes are a header line, then `name=value` lines for each field, then `notes_sha512=`.
  - Python and C build them the same way; the C test checks a feed signed by Python.
- Settings: `ENV:OpenCode/update`, else `ENVARC:OpenCode/update` (ENV: lasts until reboot). Keys: `channel=`, `feed=` (with `{channel}` and `{target}`), `ca=`, `check=0`.
- The install folder is the program's folder:
  - `Update/` holds the next version, with `.files` and `.ready`;
  - `Previous/` holds the replaced files;
  - `Update/.applying` lets an interrupted apply carry on.
- Restart: the app starts `OCUpdate APPLY WAIT RUN DIR=<its folder>` and quits. OCUpdate waits for the ARexx port `OPENCODE.1` to go away, swaps the files and starts the new `OpenCode`. The old run's arguments are not passed on.

## Host range

- `app/oc_version.h` holds `OC_HOST_MIN "2.4.0"` and `OC_HOST_MAX "2.8.0"` (2.5.0 in release 1.0.0, 2.7.0 in 1.0.1 to 1.0.3; raised 2026-12-31, in 1.0.4, see [Upstream Tracking](upstream-tracking.md)). A build works with servers from host_min up to, but not including, host_max. The release signs both into the feed.
- On every connect the app reads the server's version from `GET /api/info`. When it is outside the build's range, a requester says to update the host (too old) or to look for an update (too new).
- An update whose host_min is newer than the server is not offered. If the feed answers first, the offer waits up to 30 s for the version.
- `OCUpdate HOST=<version>` refuses such an update in CHECK and FETCH. STATUS shows the range.

## Archive compression

- Archives are LHA `-lh5-`, as LHa for UNIX writes them: an 8 KB window and static Huffman blocks. `tools/lha/lh5enc.c` packs them; `oc_lha_unpack()` reads `-lh0-` and `-lh5-`.
- The app folder (31235480 bytes) packs to 8386356 bytes. bsdtar and 7-Zip read the archives.
- Release archives went from 31229854 to 8391565 bytes (QEMU) and from 31232310 to 8392229 bytes (Dell).

## Upstream job

- `ci/upstream.sh` with no argument compares the pinned tag with the newest upstream tag.
- `TAG --check` fetches the tag and runs apidiff and ocgen into `build/upstream/`; it changes nothing.
- `TAG` moves the submodule and runs gen, gen-check, test, test-live, aros and aros-dell. It stops before that when apidiff reports a broken bound operation or event.
- `--release` also raises the patch version, writes `dist/notes/<V>.md` and signs a dev release. Committing and `--publish` stay manual.
- A daily systemd user timer runs it on the build machine (`ci/upstream-cron.sh`; installed with `ci/systemd/install.sh`, removed with `install.sh remove`). When a newer tag appears, it builds and signs a dev release and shows a desktop notice.

## First release

- 0.8.1, built for OpenCode 2.4.4, is published on the dev channel: GitHub pre-releases `v0.8.1` and `feed-dev`.
- On the Dell, OCUpdate went from 0.8.0 to 0.8.1 straight from GitHub over HTTPS: CHECK 283 ms, FETCH 4597 ms. Then APPLY, `Version` printed `OpenCode 0.8.1 (12/04/26)`, and ROLLBACK worked.
- The QEMU lane has no internet, because it runs in a network namespace without outside access.
- In the app on the Dell, a build labelled 0.8.0 with the channel set to dev (in `ENV:`) printed `update 0.8.1 ready, restarting`. The restarted app was `OpenCode 0.8.1 (12/04/26)` and answered QUIT over ARexx.

## Results

| Where | Result |
|---|---|
| Host unit | `PASS update: 45 checks, 0 failure(s)` |
| Host live feed | `PASS update-live: 23 checks, 0 failure(s)` |
| QEMU OCUpdate | CHECK, FETCH (26941 ms), APPLY, ROLLBACK; tampered feed "bad signature"; wrong channel refused |
| QEMU app | `update 0.8.1 ready, restarting`; the restarted app reports 0.8.1 |
| Dell | unit 45 checks; FETCH 1603 ms, APPLY, ROLLBACK; HTTPS to GitHub works (404: nothing published yet) |
| Release dry run | 0.8.0 signed for dev, promoted to beta |
| Dell, in-app from GitHub | `update 0.8.1 ready, restarting`; the summary said FAIL only because the new server had `0 sessions` |
| Slice 2, host | update 57 checks; update-live 30 checks; app 131 checks |
| Slice 2, QEMU | FETCH of the -lh5- archive 26752 ms; the unpacked app reports `server 2.4.4 in range`; `update found 0.8.1, needs server 2.6.0`; `update 0.8.1 ready, restarting` |
| Slice 2, Dell | update 57 checks; FETCH 3730 ms; APPLY, STATUS, ROLLBACK |
| Upstream job | `v2.4.2 --check` stopped on bound breaks (`experimental.space.deleted: schema removed`); `v2.4.4`: 27 additive, 6 breaking, 0 bound; gen, tests and gates passed; aros-test 6/6 on QEMU and the Dell |

## AROS notes

- curl keeps a bsdsocket base per task. A program that ends without `oc_aros_tls_task_exit()` leaves "unfreed signal 0x10000".
- AROS `Rename` moves the files of a running program. The loaded copy stays in memory, so OCUpdate can replace itself.
- AROS `Version` shows only version.revision ("OpenCode 0.8" for 0.8.1).
- Found during the test: the main loop read `oc_app_info()` with no server connected, so the connect window crashed. That value is now read only when connected.

## Release 1.0.0

- 2026-12-07: `ci/release.sh 1.0.0 stable --publish`, then `promote 1.0.0 beta` and `dev`. `v1.0.0` is a full release with `OpenCode-1.0.0-aros-x86_64.lha` (8421983 bytes), `OpenCode-1.0.0-aros-x86_64-dell.lha` (8422504 bytes) and `OpenCode-1.0.0-src.tar.gz` (1692519 bytes); the files on GitHub match the local ones.
- The Dell now has the app in `SYS:Utilities/OpenCode` (before, only the worker was installed there). `OCUpdate STATUS`: `installed 1.0.0, target aros-x86_64-dell, channel stable`; `OCUpdate CHECK`: `OpenCode 1.0.0 is up to date (stable channel)`.
- Its agent (e6320) refuses many jobs with "exec_result carries no 'proto' field ... (needs proto>=2)"; one command per job, retried, goes through. An exec sometimes shows the previous command's output. Puts need `--chunked-put` and report `sha_ok=None ... MISMATCH` (no checksum from the agent), so sizes are checked with List.

- 2026-12-07: the recipe moved from AROS Contrib (pull request 97, closed) to AROS Ports (`network/opencode`, aros-development-team/ports#28), because OpenCode is a port. See [Packaging a Program for AROS Ports](../aros/ports-packaging.md).

## Open points

- 2026-12-23: the SDK of the aros-x86_64 target is lost, so `ci/release.sh` cannot build that archive; aros-x86_64-dell builds. Raw: [SDK lost, build fixed](../../raw/port/2026-12-23-aros-sdk-lost-and-build-fix.md)
  > **Status: Outdated** (2026-12-30) The SDK was rebuilt from AROS commit 9c39558be3 and both targets build again.
- 2026-12-30: each SDK has its own jansson, OpenSSL and curl, because a set links only with the AROS it was built for: `build/sdk` uses `build/deps/aros`, `build/sdk-dell` uses `build/deps/aros-dell`. `ci/aros-env.sh` picks the set. An undefined `__crt_curlocale` at link time means libraries (or the toolchain's libc++) from a newer AROS than the SDK.
- The aros-x86_64 build passed its unit tests, live tests, app window and worker in QEMU; the release packages have not been run. Raw: [aros-x86_64 SDK rebuilt](../../raw/port/2026-12-30-aros-x86_64-sdk-rebuilt.md)
- 2026-12-30: 1.0.1 is published on stable, beta and dev, all three feeds signed with a new key. The first signing key was lost with an earlier install of this machine, and the owner had a new one made (public half `4e45f0b8613b46ea98b8dad2f4e882ebda416f89dbc86ab9259ee86d37532e59`). Installed copies trust only the key they were built with, so everyone on 1.0.0 has to install 1.0.1 by hand; 1.0.0's automatic check stays silent about the new feed. Keep copies of the key off this machine. If it is missing again, look for a copy first; never run `keygen` just to get past the error. The packages update, install and run in QEMU for both targets. Raw: [release 1.0.1 prepared](../../raw/port/2026-12-30-release-1.0.1-prepared.md)
- 2026-12-30: 1.0.1 runs on the Dell. 1.0.0 there refused the new feed (`feed: bad signature`), 1.0.1 reads the public stable, beta and dev feeds as up to date, and the app passed an ARexx run against 2.6.7 and starts from its icon. Installing over 1.0.0 leaves the old `Catalogs/deutsch` and `Catalogs/nederlands`; harmless. Not run there: the Installer, a real update download. Raw: [release 1.0.1 on the Dell](../../raw/port/2026-12-30-release-1.0.1-on-the-dell.md)
- 2026-12-30: 1.0.2 is published on stable, beta and dev: the Connect window fix. In QEMU the published 1.0.1 updates itself to it with the signed feed and rolls back, on both targets. `ci/release.sh` makes the source archive from HEAD, so commit the version bump before the run that is to be published. If a publish stops with a GitHub error, run the same command again: it replaces files by deleting them first, so a file can be missing until then. The Dell updated itself to 1.0.2 from the public feed with OCUpdate and the app reconnected; the update from inside the app and a rollback have not been run there. Raw: [release 1.0.2 prepared](../../raw/port/2026-12-30-release-1.0.2-prepared.md); [release 1.0.2 published](../../raw/port/2026-12-30-release-1.0.2-published.md)
- 2026-12-31: 1.0.3 is published on stable, beta and dev: the ARexx LASTREPLY fix. In QEMU the published 1.0.2 updates itself to it with the signed feed and rolls back, on both targets; the Installer, the worker and real ARexx scripts pass with the packages. The Dell updated itself from the published 1.0.2 to 1.0.3 from the public feed with OCUpdate, and the app reconnected. Raw: [release 1.0.3 prepared](../../raw/port/2026-12-31-release-1.0.3-prepared.md); [release 1.0.3 published](../../raw/port/2026-12-31-release-1.0.3-published.md)
- 2027-01-02: Dell testing after the agent reconnected: `LANE=dell ci/aros-test.sh` 7/7; `test_app` 133/147 on the Dell (all 14 failures are the shared-disk `@file`/worktree sections; 147/147 on the host); Blood `aros.sh aros-x86_64-dell` passes with `oc_conn` wired, `locktest` and both `oclive` pass on the Dell. Raw: [Dell testing](../../raw/port/2027-01-02-dell-testing.md)
- 2027-01-01: 1.0.5 published on stable, beta and dev (tag at `bbc8961`, on the owner's approval): the store no longer crashes on a damaged event without an `id`. Published with `promote`, so the archives are the prepared ones; downloads without a login match the local hashes and all six feeds verify. The Ports recipe moved to 1.0.5. The Dell updated itself from 1.0.4 with OCUpdate and the public stable feed (backup to `SYS:OpenCode-1.0.4-backup`); STATUS 1.0.5, CHECK up to date, binaries read back equal to the published package. Raw: [release 1.0.5 on the Dell](../../raw/port/2027-01-01-release-1.0.5-on-the-dell.md); [release 1.0.5 published](../../raw/port/2027-01-01-release-1.0.5-published.md)
- 2027-01-01: 1.0.5 prepared (not published): the store no longer crashes on a damaged event without an `id` (a5845b0). `ci/release.sh 1.0.5 stable` without `--publish` passes, both AROS builds pass their gates, `aros_lint` is 0 ERR and both signed stable feeds verify; the source archive is from the version commit `71820f9`. Not done: the QEMU update from the published 1.0.4, the beta and dev feeds, the packages on the Dell. Raw: [release 1.0.5 prepared](../../raw/port/2027-01-01-release-1.0.5-prepared.md)
- 2026-12-31: 1.0.4 (published 2027-01-01 on stable, beta and dev): OpenCode 2.7 servers without a warning, and right waiting messages after an undo. In QEMU the published 1.0.3 updates itself to it with the signed feed and rolls back, on both targets; the Installer, the worker, the app and a real undo pass against 2.7.0. On 2027-01-01 the package also passed on the Dell from its own folder, and after publishing the Dell updated itself to it from the public feed; the folder ocworker ran from could not be deleted afterwards, cause unknown. Raw: [release 1.0.4 published](../../raw/port/2027-01-01-release-1.0.4-published.md); [release 1.0.4 prepared](../../raw/port/2026-12-31-release-1.0.4-prepared.md); [release 1.0.4 on the Dell](../../raw/port/2027-01-01-release-1.0.4-on-the-dell.md)
- 0.8.1 is published on the dev, beta and stable channels (`feed-dev`, `feed-beta`, `feed-stable`); `v0.8.1` is a full release, marked Latest. Each publish (`ci/release.sh ... --publish`) needs the owner's OK.
- The build follows upstream v2.4.5 (moved with `ci/upstream.sh`).
- Every build opens bsdsocket.library at start (AROS net.lib's autoinit): without a running TCP/IP stack OpenCode, ocworker and OCUpdate show "Unable to open bsdsocket.library version 4 or later" instead of starting.
  > **Status: Outdated (2026-12-05)** — fixed: no net.lib; the programs start without a stack and report "no TCP/IP stack is running (start it in Prefs/Network)" (OCUpdate `rc=20`); proven on AROS built from the AROS tree, on the QEMU lane and on the Dell (6/6 test programs; OCUpdate CHECK over HTTPS). Release 0.8.2 (OpenCode 2.4.5) is published on the dev, beta and stable channels (`v0.8.2` is a full release, marked Latest) (`v0.8.2`, pre-release, with `OpenCode-0.8.2-src.tar.gz`); the files on GitHub match the local ones.
- Aminet packages: `ci/aminet.sh 0.8.1` writes `OpenCode.lha` (aros-x86_64) and `OpenCode-smp.lha` (aros-x86_64-dell) with their `.readme`, from the signed release archives; it checks Aminet's rules (names at most 30 characters, Short: at most 40, lines at most 78). Aminet lists no x86-64 AROS architecture value; the readme says `x86_64-aros`.
- Uploading to Aminet (FTP to ftp://main.aminet.net/new) or AROS Archives is manual and needs the uploader's name and address (`OC_UPLOADER`).
- Distribution through AROS contrib (the owner's choice): `dist/contrib/Networking/Apps/OpenCode/mmakefile.src` builds OpenCode, ocworker and OCUpdate from the release's `OpenCode-<V>-src.tar.gz` with `-DOC_UPDATE_CHECK=0`. It points at 0.8.2, which is not released yet. Built in an AROS tree (pc-x86_64): all three programs and both catalogs; on AROS built from that tree, OpenCode connected (`PASS desktop: connected, 200 sessions, ...`) with the German catalog. See [Packaging a Program for AROS Contrib](../aros/contrib-packaging.md).

## See Also

- [Upstream Tracking](upstream-tracking.md)
- [LHA Archives for AROS](../aros/lha-archives.md)
- [Packaging a Program for AROS Contrib](../aros/contrib-packaging.md)
- [bsdsocket.library and the TCP/IP Stack on AROS](../aros/bsdsocket-and-tcpip-stack.md)
- [Update Feeds and Release Channels](../opencode/update-and-release-channels.md)
- [Phase 5 Machine Worker](phase5-worker.md)
