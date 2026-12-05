# Starting without a TCP/IP stack

> Source: project work log (this repository): ocore/src/oc_aros_tls.c, ocore/src/oc_sys.c, ocore/src/oc_net.c, tests/net/test_net.c, build/nostack-serial.log, build/vm aros-test run; AROS source build/aros-core (workbench/network/common/lib/net/autoinit.c, strerror.c)
> Collected: 2026-12-05
> Published: 2026-12-05

## Cause

- `workbench/network/common/lib/net/autoinit.c`: `struct Library *SocketBase = NULL;` and `_STI_200_openSockets()`, registered with `ADD2INIT(AROS_openSockets, 10)`. When `OpenLibrary` fails it shows an EasyRequest "Unable to open bsdsocket.library version 4 or later" with "Exit %s" and returns 20. Its comment: "These functions are linked in only if the program references the global symbol "SocketBase"."
- Link trace (`-Wl,-y,SocketBase`, `--why-extract`) of OCUpdate: `SocketBase` is referenced by OpenSSL (`libssl-lib-quic_reactor.o`, `libcrypto-lib-bio_sock.o`, `bss_sock.o`, `bss_conn.o` and others) and by net.lib's `strerror.o`; `libnet.a(autoinit.o)` was extracted for `SocketBase`. jansson's `load.o` pulled net.lib's `strerror`, and `libssl-lib-qlog.o` its `getpid`.
- curl does not use the global: on AROS it opens a base per task (`Curl_aros_SocketBase()` in `lib/amigaos.c`). With no stack that returns NULL and curl would call through it.
- Linked without `-lnet`, the only undefined symbol was `SocketBase`; `strerror` and `getpid` came from `libposixc.a`. `miami_autoinit.o` was not extracted.

## Change

- `oc_aros_tls.c` defines `SocketBase` and opens it with `ADD2INIT` (and the errno pointer through `SocketBaseTags`); when no stack runs it stays NULL and the program starts.
- `-lmiami -lnet` removed from `ALIBS` in the Makefile and `miami net` from the contrib recipe's libraries.
- `oc_net_up()` (oc_sys.h): AROS `Curl_aros_SocketBase() != NULL`, checked again each time; POSIX 1 unless `OC_TEST_NO_STACK` is set. Text `OC_NET_NO_STACK`: "no TCP/IP stack is running (start it in Prefs/Network)".
- Checked before each transfer: requests (reply `OC_NET_ECONNECT` with that text), the event stream (state error), `oc_pair`, OCUpdate's fetch, `oc_ws`, ocworker's link. `oc_task_wait` and `oc_task_wait_fd` wait for the wake signal or the time without `WaitSelect` when there is no stack.

## Results

- No binary in `build/aros` or `build/aros-dell` contains "Unable to open bsdsocket" or "Unable to open miami".
- Host: `PASS net: 24 checks, 0 failure(s)` (was 20; the new test: no stack -> ECONNECT with the text, stream error, pairing error, then a request works once `OC_TEST_NO_STACK` is unset). All other host tests pass; both gates `PASS gates: 23 file(s), r12=0, libpthread absent`.
- AROS built from the AROS tree (QEMU, boot ISO with no stack, test edits removed afterwards and the ISO rebuilt; throwaway server on 127.0.0.1:4199, stopped, password file deleted), the project's `build/aros` programs:
  - `OCUpdate: no TCP/IP stack is running (start it in Prefs/Network)`, `OCTEST ocupdate-nostack rc=20`
  - `OCTEST ocworker-nostack rc=2` (usage exit)
  - `FAIL desktop: not connected, 0 sessions, ...`, `OCTEST opencode-nostack rc=5`
  - after AROSTCP started (`[AROSTCP] net0 is now online.`): `server 2.4.4: in range`, `OCTEST ocupdate rc=0`; `PASS desktop: connected, 200 sessions, 14 projects, 2 agents, 61 models, ...`, `OCTEST opencode rc=0`
- QEMU lane (ABI v1 image): `PASS aros-test (qemu): 6/6 programs`.
- Not run: the Dell.

## Dell and the 0.8.2 dry run

- Dell (`LANE=dell ci/aros-test.sh`, `build/aros-dell`): `PASS aros-test (dell): 6/6 programs`; the agent's own line said `RESULT: FAIL (agent e6320, session 3)`, as in earlier runs.
- Dell, network with the new start-up: `OCUpdate CHECK DIR=RAM:ocnet CA=RAM:ocnet/cacert.pem` (from `build/aros-dell`, in RAM:, removed afterwards) fetched the stable feed over HTTPS: `OpenCode 0.8.2 is up to date (stable channel)`, rc=5 (OCUpdate's "up to date" code).
- `dist/notes/0.8.2.md` now names OpenCode 2.4.5 and the start without a stack.
- `ci/release.sh 0.8.2 dev` (not published): rc=0, `OpenCode-0.8.2-aros-x86_64.lha: 6 file(s), 8394599 bytes`, `OpenCode-0.8.2-aros-x86_64-dell.lha: 6 file(s), 8395703 bytes`, `PASS feed dev/aros-x86_64 0.8.2`, `PASS feed dev/aros-x86_64-dell 0.8.2`, `PASS release 0.8.2 signed for the dev channel in build/dist (not published; add --publish)`. The feed has `upstream_version` `2.4.5`. `OpenCode-0.8.2-src.tar.gz` 988384 bytes, with the new `oc_aros_tls.c`.

## 0.8.2 published on dev

- Owner: "Yes, publish 0.8.2". Notes and records committed and pushed first (`e8abad1`).
- `ci/release.sh 0.8.2 dev --publish`: rc=0, `PASS feed dev/aros-x86_64 0.8.2`, `PASS feed dev/aros-x86_64-dell 0.8.2`, `PASS release 0.8.2 published on the dev channel`.
- GitHub `v0.8.2`: pre-release, target `e8abad116cb39a569d27629350c9edd031e0435b`; assets `OpenCode-0.8.2-aros-x86_64-dell.lha` 8395703, `OpenCode-0.8.2-aros-x86_64.lha` 8394599, `OpenCode-0.8.2-src.tar.gz` 987748.
- Downloaded back from GitHub: both `feed-dev` feeds, the source archive and the aros-x86_64 archive are byte-identical to `build/dist`; the feed says `0.8.2` `2.4.5`, and the archive's SHA-512 matches it. The contrib recipe's URL (`releases/download/v0.8.2/OpenCode-0.8.2-src.tar.gz`) now serves the archive.

## 0.8.2 promoted to beta

- Owner: "Yes, promote to beta".
- `ci/release.sh promote 0.8.2 beta --publish`: rc=0, `PASS feed beta/aros-x86_64 0.8.2`, `PASS feed beta/aros-x86_64-dell 0.8.2`, `PASS release 0.8.2 published on the beta channel`.
- Both `feed-beta` feeds downloaded from GitHub are byte-identical to `build/dist/feed-beta`; each says `0.8.2` `2.4.5`, and each archive's SHA-512 (the dell archive downloaded from `v0.8.2`) matches its feed. `v0.8.2` stays a pre-release.

## 0.8.2 promoted to stable

- Owner: "Yes, promote to stable".
- `ci/release.sh promote 0.8.2 stable --publish`: rc=0, `PASS feed stable/aros-x86_64 0.8.2`, `PASS feed stable/aros-x86_64-dell 0.8.2`, `PASS release 0.8.2 published on the stable channel`.
- `gh release edit v0.8.2 --prerelease=false --latest`: `gh release list` shows `OpenCode for AROS 0.8.2	Latest	v0.8.2`.
- Both `feed-stable` feeds downloaded from GitHub are byte-identical to `build/dist/feed-stable`; each says `0.8.2` `2.4.5`, and each archive's SHA-512 matches its feed.

## Aminet packages and the contrib branch for 0.8.2

- `ci/aminet.sh 0.8.2` (OC_UPLOADER not set): `build/dist/aminet/0.8.2/OpenCode.lha: 7 file(s), 8395744 bytes`, `build/dist/aminet/0.8.2/OpenCode-smp.lha: 7 file(s), 8396847 bytes`, `PASS aminet 0.8.2: packages in build/dist/aminet/0.8.2 (not uploaded)`. The readme's Uploader line still says `(set OC_UPLOADER to your name and address)`.
- Contrib recipe rebuilt in the AROS tree with the published archive (`aros-ports/OpenCode-0.8.2-src.tar.gz`, byte-identical to the one on GitHub) and without `miami net`: `make contrib-networking-apps-opencode` rc=0; OpenCode 11226016, ocworker 10951224, OCUpdate 10932672 bytes; no "Unable to open bsdsocket" text; `PASS gates: 3 file(s), r12=0, libpthread absent`.
- Local branch `networking-apps-opencode` in the contrib clone (`build/contrib`), commit `bd0afa84 Networking/Apps/OpenCode: add OpenCode for AROS 0.8.2` (one file, 96 lines) on `cda71d6f`; not pushed, no fork, no pull request. Draft description: `build/contrib-pr-body.md`.

## Contrib pull request

- Owner: "open the PR for AROS contrib. We will ignore Aminet for now".
- `gh repo fork aros-development-team/contrib --clone=false`: `https://github.com/Ashahell/contrib`; branch `networking-apps-opencode` (`bd0afa84`) pushed to it.
- Pull request: https://github.com/aros-development-team/contrib/pull/97, "Networking/Apps/OpenCode: add OpenCode for AROS 0.8.2", base `master`; state `OPEN`, mergeable `MERGEABLE`, one file `Networking/Apps/OpenCode/mmakefile.src`, no checks.
- Aminet upload set aside by the owner.
