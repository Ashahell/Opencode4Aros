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
