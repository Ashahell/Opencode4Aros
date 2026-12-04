# Phase 6 slice 1: signed update feed, OCUpdate, in-app update, release script

> Source: project work log (this repository): ocore/src/oc_update.c, app/ocupdate.c, app/aros/opencode.c, tools/release/ocrelease.py, tools/lha/mklha.py, ci/release.sh, tests/unit/test_update.c, tests/live/test_update.sh
> Collected: 2026-12-04
> Published: 2026-12-04

## Decisions

- Asked at the start of Phase 6 (PLAN.md section 9, item 3). Hosting: "GitHub Releases (Recommended)". Signing key: "Local file, mode 600 (Recommended)".
- `tools/release/ocrelease.py keygen` wrote `~/.config/opencode-aros/release-ed25519.key` (`-rw-------`, 65 bytes: a 32-byte seed in hex). Its public key, `387b875d2b21e90b399c3b2a6d33f591f5b1cd6cb586ff6deaa5b295a168e627`, is compiled into the app from `app/update_key.h`.
- Feed: one JSON file per channel and target with channel, target, version, upstream_version, host_min, host_max, url, sha512, size, date, notes and sig. The signature covers the line `opencode-aros-update/1`, then `name=value` lines for each field, then `notes_sha512=`. Python (`ocrelease.py message`) and C (`oc_update_message`) build the same bytes.
- Targets follow the two struct layouts: `aros-x86_64` (make aros) and `aros-x86_64-dell` (make aros-dell).
- Default feed URL: `https://github.com/Ashahell/Opencode4Aros/releases/download/feed-{channel}/{target}.json`. The default channel is stable. Settings live in `ENVARC:OpenCode/update` (channel=, feed=, ca=, check=0).
- Archive: an LHA with stored (-lh0-) level-2 entries, written by `tools/lha/mklha.py --tree`, with every file under `OpenCode/`. A small reader in `oc_update.c` checks the header and data CRCs. It refuses names with "..", ":" or "\\", and files outside the root.
- Install folder: the program's folder. `Update/` holds the next version, with `.files` and `.ready`. `Previous/` holds the replaced files. `Update/.applying` lets an interrupted apply carry on.
- HTTPS: `cacert.pem` (the host's CA bundle, 182304 bytes) ships beside the program. The signature and the SHA-512 are the trust; TLS is not.

## Host

- `test_update` (versions, feed parse, the signature from ocrelease.py, a C-signed feed, a tampered version and notes, a newline refused, LHA unpack, apply, rollback, a resumed apply): `PASS update: 45 checks, 0 failure(s)`.
- `tests/live/test_update.sh` runs a local HTTP feed signed with the fixture key (channel "test"). It covers CHECK, FETCH, STATUS, APPLY RUN, ROLLBACK, a tampered feed, a changed archive, an up-to-date feed and a feed for another channel. First run: unpacked files lost their execute bit ("OCUpdate: Permission denied"). The unpacker now applies the archive's UNIX mode on the host. Then: `PASS update-live: 23 checks, 0 failure(s)`.

## QEMU lane (AROS ABI v1 image)

- A copy of 0.8.0 was put in RAM:ocinst with `ocfetch -x 10.0.3.2 4097 /ocinst.tar RAM:` (31180800 bytes). The feed and archive came from an `http.server`, bridged into the lane's network namespace on port 4097.
- `OCUpdate CHECK` printed `OpenCode 0.8.1 is available (installed: 0.8.0, test channel, 31163840 bytes, ...)`. FETCH took 26941 ms and printed `OpenCode 0.8.1 is ready; it is applied at the next start`.
- APPLY WAIT took 19 ms; the 0.8.0 files went to `RAM:ocinst/Previous`. ROLLBACK put them back.
- Each run first printed `*** 'RAM:ocinst/OCUpdate' returned with unfreed signal 0x10000`: curl's bsdsocket base. OCUpdate now calls `oc_aros_tls_task_exit()` before it ends, and the line is gone.
- Tampered notes: `OCUpdate: feed: bad signature`. Wrong channel: `OCUpdate: feed is for test/aros-x86_64, not beta/aros-x86_64`.
- `test_update RAM:fix RAM:upds`: `PASS update: 45 checks, 0 failure(s)`.
- The app has a Project menu item "Check for updates..." and checks at start and every 24 h (`check=0` turns that off). The `UPDATE` switch answers its requesters itself, for tests.
- In the app (`OpenCode http://10.0.3.2:4096 PASSWORD=... SECS=120 UPDATE`):
  - It printed `PASS desktop: connected, 18 sessions, ... update 0.8.1 ready, restarting, 0 notices`.
  - 20 s later RAM:ocinst held the 0.8.1 build and `Previous`.
  - `OCUpdate STATUS` printed `installed 0.8.1`.
  - `ocrexx OPENCODE.1 QUIT` gave `rc=0`: the restarted 0.8.1 app was running.
  - AROS `Version` printed `OpenCode 0.8` (it shows version.revision only).
- On the first try the restarted app crashed in its connect window: "Error: 0x80000003 - Illegal address access", "Function oc_app_info". The main loop read `oc_app_info(G.oc)` before any server was connected (since the Phase 4 finish commit 61712da). That value is now read only when connected.

## Dell (aros-dell build, RAM:ocinst)

- `test_update`: `PASS update: 45 checks, 0 failure(s)`.
- CHECK found 0.8.1 (31232310 bytes). FETCH took 1603 ms. APPLY then STATUS printed `installed 0.8.1, target aros-x86_64-dell`. ROLLBACK then STATUS printed `installed 0.8.0`.
- `OCUpdate CHECK CHANNEL=dev` against GitHub over HTTPS with the shipped cacert.pem returned `The requested URL returned error: 404`: TLS worked, and no feed is published yet.

## Release script

- `ci/release.sh 0.8.0 dev` ran make test, make aros and make aros-dell (the gates), then packaged `OpenCode-0.8.0-aros-x86_64.lha` (31229854 bytes) and `OpenCode-0.8.0-aros-x86_64-dell.lha` (31232310 bytes).
  - It signed `feed-dev/<target>.json`, verified both, and ended with `PASS release 0.8.0 signed for the dev channel in build/dist (not published; add --publish)`.
- `ci/release.sh promote 0.8.0 beta` signed beta feeds for the same archives.
- With `--publish` the script uploads with gh: the archives to release `v<V>` and the feeds to release `feed-<channel>`, both tagged at the pushed HEAD. It was not run.

## Gates

- `make aros` and `make aros-dell`: `PASS gates: 23 file(s), r12=0, libpthread absent`.
