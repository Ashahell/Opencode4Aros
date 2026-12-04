# Phase 6 Updater and Release Pipeline

> Sources: project work log, 2026-12-04
> Raw: [Phase 6 slice 1: updater](../../raw/port/2026-12-04-phase6-updater.md)
> Updated: 2026-12-04

## Overview

OpenCode on AROS updates itself from a signed feed on GitHub Releases. The app checks at start and once a day, asks before downloading, checks the archive, and installs it when it restarts. `OCUpdate` does the same from the shell and can roll back. `ci/release.sh` builds, tests, packages and signs a release. It publishes to GitHub only with `--publish`.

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
| `tools/lha/mklha.py --tree` | the archive: stored LHA, every file under `OpenCode/` |
| `ci/release.sh` | `VERSION [CHANNEL] [--publish]` and `promote VERSION CHANNEL [--publish]` |

## Feed and install folder

- Feed fields: channel, target, version, upstream_version, host_min, host_max, url, sha512, size, date, notes and sig.
  - The signed bytes are a header line, then `name=value` lines for each field, then `notes_sha512=`.
  - Python and C build them the same way; the C test checks a feed signed by Python.
- Settings: `ENVARC:OpenCode/update`. Keys: `channel=`, `feed=` (with `{channel}` and `{target}`), `ca=`, `check=0`.
- The install folder is the program's folder:
  - `Update/` holds the next version, with `.files` and `.ready`;
  - `Previous/` holds the replaced files;
  - `Update/.applying` lets an interrupted apply carry on.
- Restart: the app starts `OCUpdate APPLY WAIT RUN DIR=<its folder>` and quits. OCUpdate waits for the ARexx port `OPENCODE.1` to go away, swaps the files and starts the new `OpenCode`. The old run's arguments are not passed on.

## Results

| Where | Result |
|---|---|
| Host unit | `PASS update: 45 checks, 0 failure(s)` |
| Host live feed | `PASS update-live: 23 checks, 0 failure(s)` |
| QEMU OCUpdate | CHECK, FETCH (26941 ms), APPLY, ROLLBACK; tampered feed "bad signature"; wrong channel refused |
| QEMU app | `update 0.8.1 ready, restarting`; the restarted app reports 0.8.1 |
| Dell | unit 45 checks; FETCH 1603 ms, APPLY, ROLLBACK; HTTPS to GitHub works (404: nothing published yet) |
| Release dry run | 0.8.0 signed for dev, promoted to beta |

## AROS notes

- curl keeps a bsdsocket base per task. A program that ends without `oc_aros_tls_task_exit()` leaves "unfreed signal 0x10000".
- AROS `Rename` moves the files of a running program. The loaded copy stays in memory, so OCUpdate can replace itself.
- AROS `Version` shows only version.revision ("OpenCode 0.8" for 0.8.1).
- Found during the test: the main loop read `oc_app_info()` with no server connected, so the connect window crashed. That value is now read only when connected.

## Open points

- Nothing is published yet. Publishing (`ci/release.sh ... --publish`) needs the owner's OK each time.
- Archives are stored, not compressed: 31229854 bytes for QEMU and 31232310 for the Dell. An lh5 decoder, or smaller binaries, would cut the download.
- The upstream-tag job (new upstream tag, then ocgen, apidiff, build, tests, sign, dev) is still to do. So is the Aminet/AROS Archives `.lha` with a readme for stable.
- host_min and host_max are signed but not yet checked against the server version.

## See Also

- [Upstream Tracking](upstream-tracking.md)
- [Update Feeds and Release Channels](../opencode/update-and-release-channels.md)
- [Phase 5 Machine Worker](phase5-worker.md)
