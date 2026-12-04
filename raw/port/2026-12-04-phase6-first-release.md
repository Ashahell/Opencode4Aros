# Phase 6: first release (0.8.1 on the dev channel) and the daily upstream timer

> Source: project work log (this repository): app/oc_version.h, dist/notes/0.8.1.md, ci/upstream-cron.sh, ci/systemd/, ci/release.sh
> Collected: 2026-12-04
> Published: 2026-12-04

## Decisions

- Asked: "Publish 0.8.1 to dev (Recommended)" and "Local systemd user timer (Recommended)". The owner then answered "Yes, commit and publish" for commit d08d8fe.

## Daily upstream timer

- `ci/upstream-cron.sh` runs `ci/upstream.sh`. When there is a newer tag, it runs `ci/upstream.sh latest --release` and shows a desktop notice (notify-send). The log is `build/upstream/cron-<date>.log`. It neither commits nor publishes.
- `ci/systemd/install.sh` installs `opencode-aros-upstream.service` and `.timer` (OnCalendar=daily, RandomizedDelaySec=1h, Persistent=true) as systemd user units; `install.sh remove` takes them away.
- Installed on this machine. A manual start logged `pinned v2.4.4, newest upstream v2.4.4` and ended with status=0/SUCCESS.
- In the systemd environment, `opencode --version` printed `opencode v2.4.4` (through the mise shims). The AROS clang, python cryptography, gh and bsdtar were all found. `ci/release.sh 0.8.1 dev` ran there to the end: `PASS release 0.8.1 signed for the dev channel`.

## Release 0.8.1

- `OC_APP_VERSION "0.8.1"` and `OC_APP_DATE "04.12.2026"`, built for OpenCode 2.4.4. The release notes are in `dist/notes/0.8.1.md`.
- `ci/release.sh 0.8.1 dev --publish` from the pushed commit d08d8fe ended with `PASS release 0.8.1 published on the dev channel`. GitHub now has the pre-releases `v0.8.1` ("OpenCode for AROS 0.8.1") and `feed-dev` ("Update feed: dev").
- Archives: `OpenCode-0.8.1-aros-x86_64.lha` 8391687 bytes and `OpenCode-0.8.1-aros-x86_64-dell.lha` 8392446 bytes.
- Both feeds, downloaded from GitHub, verified: `PASS feed dev/aros-x86_64 0.8.1` and `PASS feed dev/aros-x86_64-dell 0.8.1`. The QEMU archive, downloaded from GitHub, matched its feed's SHA-512.

## Dell: update from GitHub over HTTPS

- 0.8.0 (aros-x86_64-dell) went into RAM:ocgh: OCUpdate and cacert.pem.
- `CHANNEL=dev HOST=2.4.4 CHECK` took 283 ms: `OpenCode 0.8.1 is available (installed: 0.8.0, dev channel, 8392446 bytes, ...)`, followed by the release notes.
- FETCH took 4597 ms. After APPLY, STATUS printed `installed 0.8.1`, and `Version RAM:ocgh/OpenCode FULL` printed `OpenCode 0.8.1 (12/04/26)`.
- The updated OCUpdate's CHECK printed `OpenCode 0.8.1 is up to date (dev channel)` (rc=5). ROLLBACK brought back `installed 0.8.0`.
- The QEMU lane has no internet, because it runs in a network namespace without outside access, so it was not updated from GitHub.

## Settings in ENV:, and the in-app update from GitHub on the Dell

- `oc_update_cfg_load()` now reads `ENV:OpenCode/update` first and `ENVARC:OpenCode/update` only when there is none, so a test or a user can change the channel until the next reboot without changing the saved settings. The published 0.8.1 still reads only ENVARC:.
- Host `PASS update: 57 checks, 0 failure(s)`. Both gates: `PASS gates: 23 file(s), r12=0, libpthread absent`.
- Test build: the current source built with make aros-dell and labelled 0.8.0 (`$VER: OpenCode 0.8.0 (04.12.2026)`), put in RAM:ocapp with OCUpdate and cacert.pem.
- A throwaway `opencode serve` ran on 192.168.1.81:4199 with its own password, and was stopped afterwards.
- On the Dell, `ENV:OpenCode/update` held `channel=dev`; ENV:OpenCode had no update file before the test, and the file was deleted afterwards.
- `OpenCode http://192.168.1.81:4199 PASSWORD=... SECS=120 UPDATE` printed `update 0.8.1 ready, restarting` and `server 2.4.4 in range`. The summary line said `FAIL desktop: connected`: the update part passed, and the other part of the check, which needs things like listed sessions, was not looked into on this new server.
- Afterwards RAM:ocapp held the 0.8.1 files from GitHub plus `Previous/`, and `Version RAM:ocapp/OpenCode FULL` printed `OpenCode 0.8.1 (12/04/26)`. The restarted app answered `RAM:ocrexx OPENCODE.1 QUIT` with `rc=0`.

## 0.8.1 promoted to beta

- Approved by the owner ("Yes, promote to beta").
- Before promoting, the local archives' SHA-512 and sizes (8391687 and 8392446 bytes) matched the published dev feeds.
- `ci/release.sh promote 0.8.1 beta --publish` ended with `PASS release 0.8.1 published on the beta channel`. GitHub now has the pre-release `feed-beta` ("Update feed: beta").
- Both beta feeds, downloaded from GitHub, verified: `PASS feed beta/aros-x86_64 0.8.1` and `PASS feed beta/aros-x86_64-dell 0.8.1`. The `v0.8.1` archives, downloaded again after the re-upload, were byte-identical to the local ones.

## Why the Dell in-app run said FAIL

- The full summary line began `FAIL desktop: connected, 0 sessions, 1 projects, 2 agents, 10 models`.
- The autotest passes only when the session list has at least one row (`G.rows_max > 0`, unless a folder test is asked), besides being connected and listing agents and models (app/aros/opencode.c). The throwaway server was new and had no sessions, so the line said FAIL. The update check in the same line (`U.result` containing "ready") passed.

## 0.8.1 promoted to stable

- Approved by the owner ("Yes, promote to stable").
- `ci/release.sh promote 0.8.1 stable --publish` ended with `PASS release 0.8.1 published on the stable channel`. GitHub now has the pre-release `feed-stable` ("Update feed: stable").
- `gh release edit v0.8.1 --prerelease=false --latest`: `v0.8.1` is now a full release, marked Latest.
- Both stable feeds, downloaded from GitHub, verified: `PASS feed stable/aros-x86_64 0.8.1` and `PASS feed stable/aros-x86_64-dell 0.8.1`. The `v0.8.1` archives on GitHub were byte-identical to the local ones.

## Aminet packages for 0.8.1

- Aminet's rules (https://aminet.net/upload.php, https://wiki.aminet.net/Uploading_instructions, https://wiki.aminet.net/The_Readme_file, read 2026-12-04): Short: at most 40 characters and the first line; file names at most 30 characters (letters, digits, dots, underscores, hyphens); readme lines at most 78 characters, LF only; Short:, Uploader:, Type: and Architecture: required; Uploader: needs a readable email address. Every archive gets a .readme of the same base name, uploaded beside it. The web form was "under maintainance"; uploads go by FTP to ftp://main.aminet.net/new (user anonymous, password the uploader's email address). A package is updated by uploading the same file name again.
- The listed Architecture: values were m68k-amigaos, ppc-amigaos, ppc-morphos, ppc-powerup, ppc-warpup, i386-aros, i386-amithlon and generic. No x86-64 AROS value was listed; the readme keeps `x86_64-aros`.
- The old readme's Short: (`Zune client for the OpenCode AI coding agent`) was over 40 characters; it is now `Client for the OpenCode AI coding agent`. The Requires: line, which held the long AROS description, is now `AROS x86-64, AROSTCP, OpenCode server 2.4.0 to before 2.5.0`; a "Two builds" section names both archives.
- `ci/aminet.sh` now writes `build/dist/aminet/<V>/OpenCode.lha` (aros-x86_64) and `OpenCode-smp.lha` (aros-x86_64-dell), each with its `.readme`. The names carry no version. The files come from the signed release archive (unpacked with bsdtar), not from the build folder, which may hold newer code. The script checks name lengths, Short:, line lengths, CR and the required fields.
- `ci/aminet.sh 0.8.1`: `OpenCode.lha` 8392831 bytes and `OpenCode-smp.lha` 8393590 bytes. Unpacked, each held the same files as its release archive plus `OpenCode.readme`. A Short: of 47 characters stopped the script with `FAIL aminet readme ...: Short: longer than 40`.
- Nothing is uploaded: the Uploader line needs the owner's name and address.
