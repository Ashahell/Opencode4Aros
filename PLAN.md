# OpenCode for AROS — Implementation Plan (all C)

Baseline: OpenCode mainline **2.4.3** (anomalyco/opencode @ 47fd6e9, 2026-12-02), AROS x86_64 + AROS-contrib @ 4e70368.
Knowledge base: [wiki/index.md](wiki/index.md). Design: [All-C client design](wiki/port/c-client-design.md), [Porting strategy](wiki/port/porting-strategy.md).

**Decision (2026-12-02): every AROS component is written in C.** One toolchain (clang 20 for AROS ABI v1, see Phase 0), the AROS SDK, and contrib libraries only.

**Status (2026-12-02): Gate G0 passed with conditions** — [Gate G0 report](wiki/port/gate-g0-report.md), [Phase 0 results](wiki/port/phase0-results.md).

---

## 1. Goals and non-goals

**Goals**
1. An AROS-native desktop app ("OpenCode" for AROS) on Zune/MUI — no web engine, no emulation.
2. Full use of OpenCode 2.x: sessions, streaming chat, tools, permissions, diffs, models/agents, MCP, multiple locations, pairing.
3. The agent can work on **AROS files and run AROS commands** (machine worker).
4. Tracks upstream mainline automatically: each upstream release yields a tested AROS build with minimal manual work; installed copies self-update.

**Non-goals (v1)**
- Running the TypeScript engine on AROS (no Bun/Node/JIT; no mmap; vfork-only).
- Porting the Electron/SolidJS desktop or the OpenTUI terminal UI.
- Rust anywhere in the AROS deliverables.
- m68k/PPC builds (C keeps them possible for v2).

## 2. Target architecture

```
AROS (all C)                                          Host: Linux/macOS VM, LAN box, or cloud
┌────────────────────────────────────────────┐       ┌─────────────────────────────────┐
│ OpenCode (Zune)                            │ HTTP  │ opencode serve --service (2.x)  │
│  ui/*  ──► ocore-c API                     │ +TLS  │  /api/*  (openapi.json)         │
│   gen/oc_types, oc_api, oc_events (ocgen)  │ SSE ◄─┤  /api/event                     │
│   oc_net · oc_sse · oc_ws · oc_store       │ WS    │  /api/experimental/machine/link │
│   oc_local · oc_md                         │       │             ▲                   │
│   curl 8.21.0 · OpenSSL 4.0.x · jansson    │       │             │                   │
│ OpenCode-Machine (C): oc_noise + fs/proc   │─Noise XX over WS────┘                   │
│ OpenCode-Update (C launcher/updater)       │       └─────────────────────────────────┘
└────────────────────────────────────────────┘
```

| Component | Language | Depends on |
|---|---|---|
| `ocore-c` (static lib `libocore.a`) | C99 | curl, openssl, jansson, codesets |
| `OpenCode` desktop | C + Zune | ocore-c, muimaster, texteditor/nlist/listtree/betterstring/busy/calltips/qrcode, application.library, locale |
| `OpenCode-Machine` worker | C | ocore-c (`oc_ws`, `oc_noise`), dos, exec |
| `OpenCode-Update` | C | ocore-c (`oc_net`), lha/unarc |
| `tools/ocgen` | Python 3 (CI host only) | upstream `openapi.json` |

## 3. Repository layout

```
/                      PLAN.md, README, LICENSE (MIT, like upstream)
upstream/              git submodule → anomalyco/opencode (pinned tag) — source of openapi.json & tests
tools/ocgen/           OpenAPI → C generator (+ golden tests)
tools/apidiff/         openapi.json / event diff between tags
ocore/                 include/ocore.h, src/{net,sse,ws,store,local,md,noise,arena}.c, gen/ (generated, committed)
app/                   Zune desktop: src/, classes/ (custom MCCs), catalogs/, icons/, mmakefile.src + Makefile
machine/               worker daemon
updater/               launcher + updater
tests/                 unit (Linux+hosted AROS), replay fixtures, fuzz, QEMU harness
ci/                    toolchain container, workflows, signing
raw/, wiki/            llm-wiki
```

Build rules for every C object (revised after Phase 0): clang 20 via `ci/x86_64-aros-cc` (`--target=x86_64-unknown-aros -mcmodel=large -mno-red-zone`, `--sysroot` = the SDK frozen in `build/sdk` by `ci/sdk-freeze.sh`), `-O2 -fno-stack-protector -fno-strict-aliasing`. ABI v1 passes the library base as the last C argument; CI gate `objdump -d | grep -c 'mov %rax,%r12'` == 0 stays. Never link libpthread (CI gate: no `__pthread_Init_Func`); `ocore/src/oc_aros_tls.c` covers curl's pthread use. curl patches: `SO_NOSIGPIPE` off on AROS, contrib's non-blocking sockets kept (`ci/build-deps.sh`).

## 4. Phases

### Phase 0 — Feasibility spikes (≈3 weeks)
| Spike | Done when |
|---|---|
| S0.1 Toolchain container | x86_64-aros-gcc + SDK + contrib curl/openssl/jansson in Docker; hello-curl links; r12 audit = 0 |
| S0.2 HTTP + auth | from hosted AROS and QEMU (`-nic user,model=e1000,ipv6=off`): curl GET an `/api/...` endpoint with Basic auth `opencode:<password>` over HTTP and HTTPS |
| S0.3 SSE | 10 min `/api/event` stream on a dedicated exec task, no AROSTCP panic; if `tcp_output` panic → neutralise curl non-blocking connect |
| S0.4 WebSocket | `curl_ws_send/recv` echo against `opencode serve` (pty socket) |
| S0.5 ocgen dry run | generator ingests all 575 schemas / 105 event variants; compiles with gcc for Linux and AROS; size report |
| S0.6 Noise | `Noise_XX_25519_AESGCM_SHA256` handshake on OpenSSL 4 passes upstream's pinned transcript vectors; `hello` exchanged with a live server |
| S0.7 Zune transcript | custom MCC renders UTF-8 Markdown + code block (freetype2/codesets) with streaming appends |
| **Gate G0** | all spikes green or a documented workaround; else re-plan |

**Phase 0 outcome (2026-12-02):** all seven spikes green on QEMU and/or the Dell E6320 (real hardware); see the [Gate G0 report](wiki/port/gate-g0-report.md). Conditions carried into Phase 1:
1. Find the Dell `Run` startup crash (our binaries crash in exec `Remove()` before `main` when started with `Run`; direct start works).
2. S0.2 over HTTPS against a real certificate.
3. QEMU lane on e1000; rerun the 10 min SSE soak and live machine link there.
4. Toolchain container = `ci/` + frozen SDK (Phase 1 step 2).
5. Server must run with `OPENCODE_FLAGS=machines` for the machine worker (Phase 5) while the link API is experimental.

**Status after Phase 1 (2026-12-02):** 2, 3 and 4 done; 1 understood. On the Dell, processes started by `Run` get no CLI (`pr_CLI = 0`, even with QEMU's Run binary), so the C startup waits for a Workbench message that never comes. This is an AROS dos/shell fix; until then start programs directly and create detached tasks in code. See [Phase 1 Foundations](wiki/port/phase1-foundations.md).

### Phase 1 — Foundations (≈3 weeks)
1. Repo, submodule, CONTRIBUTING (AROS C rules above; `IPTR`; no `fork`; `VOL:name` never `VOL:/`; no constructors in libraries; lazy init).
2. CI: Linux build + unit tests + ASan/UBSan + libFuzzer targets; AROS cross-build; `.lha` packaging.
3. `tools/ocgen` v1 (rules in [All-C client design](wiki/port/c-client-design.md)): types, encoders/decoders, endpoint wrappers, event union; golden tests; "regenerate and diff" CI gate.
4. `tools/apidiff`: additive vs breaking report per tag.
5. Test harness: replay fixtures recorded with upstream `http-recorder`; hosted-AROS runner; QEMU runner (log upload via httppost, HMP `screendump`).

**Phase 1 status (2026-12-02):** steps 1–4 done. Step 5: replay fixtures (`make record`, upstream recorder format) plus QEMU and Dell runners (`ci/aros-test.sh`); the hosted-AROS runner is still open (no hosted build here). Toolchain container: `ci/container.sh`. Upstream pinned at v2.4.3 (561 schemas, 195 operations; the earlier 575 counts came from a dev snapshot).

### Phase 2 — `ocore-c` (≈6 weeks)
- `oc_arena`: per-response arenas; one free per response; bounded pools (no fragmentation creep).
- `oc_net`: network task owning a curl multi handle; requests arrive by exec message port; replies posted back + `Signal()` to the UI task; Basic auth / pairing session token; 401 or connect failure → rediscover, never resend a possibly-delivered request.
- `oc_sse`: parser, `server.connected` first, silence timeout, reconnect with backoff, bounded batch queue, adjacent-delta merge, resync on reconnect.
- `oc_ws`: curl WebSocket wrapper (pty, client MCP socket, machine link).
- `oc_store`: C port of upstream cli-rs store — sessions, messages, parts, permissions, forms, projects, locations, shells; change log of 256 revisions with `oc_store_changes_since(rev)`.
- `oc_local`: `ENVARC:OpenCode/` (servers, password via keyfile, pins, history, `cli.json` subset).
- Public API `ocore.h`: `oc_init`, `oc_connect`, `oc_pair`, `oc_call_<op>` (generated), `oc_store_*`, `oc_events_signal`, `oc_free`.
- Tests: upstream cli-rs store/event test cases ported to C; replay suites green on Linux and hosted AROS; fuzzers for SSE parser and decoders.
- **Gate G2**: 1 h live soak on AROS, store matches server, `Avail` delta stable. **Passed 2026-12-03** on QEMU and the Dell (`wiki/port/gate-g2-report.md`).

### Phase 3 — Desktop MVP (≈6 weeks)
| Feature | Zune |
|---|---|
| Connect: URL, password, pair code, saved servers | Window, BetterString (no phone pairing: not wanted) |
| Projects/locations + session list | Listtree / NList |
| Streaming transcript, tool-call cards, collapsible parts | custom `OCTranscript.mcc` |
| Prompt composer, slash commands, @file completion, history | TextEditor + Calltips |
| Model/agent picker, abort, retry | Popupmenu, Cycle |
| Permission + form requests | modal Window |
| Status: connection, tokens, cost | Text + Busy |
- **Exit**: full coding session from AROS against a host server on QEMU and real hardware.
- Progress (2026-12-03): slice 1 (connect, session list, transcript with tool cards, prompt, abort, permissions) and slice 2 (server session list, project filter, agent/model pickers, slash commands, history, saved servers) pass on QEMU and the Dell; slice 3 (forms, @files, pairing, queued prompts) too. **Exit run passed on the Dell and on QEMU** (a free model wrote, built, ran and committed a C program from the AROS desktop; on QEMU through a socket bridge to a host server); slice 4 adds click-to-toggle tool cards and incremental transcript layout; slice 5 adds folders (locations); phone pairing by QR code was built and then removed as unwanted. **Phase 3 complete.** See `wiki/port/phase3-desktop.md`.

### Phase 4 — Desktop parity (≈8 weeks)
- Diff viewer (`OCDiff.mcc`, unified/side-by-side, accept/revert), file browser, search.
- MCP, plugins list, providers/credentials, usage, worktrees, VCS panel.
- Multi-window/tabbed sessions, `application.library` notifications, AppIcon/AppWindow file drop, clipboard via codesets.
- ARexx port: `PROMPT`, `NEWSESSION`, `ABORT`, `GETSTATUS`, `OPEN`.
- Locale catalogs (`.cd/.ct`), keyboard shortcuts, Zune prefs theming.
- `parity/deviations/*.md` in upstream cli-rs format.
- Progress (2026-12-03): slice 1 (changes viewer unified/side by side with revert, file browser, session title search) passes on QEMU and the Dell; on the Dell a model edit was diffed and reverted on disk. The protocol has no text-search route yet. Slice 2 (status window: MCP connect/disconnect, providers, plugins, usage, git branch and changed files) passes on QEMU and the Dell; worktrees, provider credentials and plugin updates remain. Slice 3 (ARexx port PROMPT/NEWSESSION/ABORT/OPEN/GETSTATUS/LASTREPLY/COPY/QUIT, menus with shortcuts, clipboard copy) passes on QEMU and the Dell. Slice 4: the model picker shows the model a session ran with (or the server default), and the prompt box is framed and labelled. Progress (2026-12-04): keys, plugin updates and worktrees in a paged status window; session tabs; `application.library` notifications (notice line without it); AppWindow file drop; Dutch and German catalogs; Zune prefs backgrounds; `parity/deviations/AR01-AR07`. All pass on QEMU and the Dell. **Phase 4 complete.** See `wiki/port/phase4-parity.md`.

### Phase 4H — Harness² on AROS
- Port google-research/harness2 (recursive harness improvement) to C on top of ocore; every proposer, composer and executor session is an OpenCode session on a server.
- H1 harness tree (c1..c8: read, write, validate, autotrigger, diff) — done, 56 golden checks against the Python original on host, QEMU and Dell.
- H2 OpenCode substrate: stage a tree into a server workspace (`/api/experimental/fs/write`), run a task as a session, render its messages as the trajectory — done (`h2/h2_oc.c`, `h2run`), 42 golden checks; live runs from host, QEMU and Dell.
- H3 proposer, context tree and prompts (verbatim), ledger — done (`h2_prompts`, `h2_context`, `h2_ledger`, `h2_proposer`, `h2_stage`, `h2prop`); 70 + 106 golden checks; a propose stage run live from host, QEMU and Dell. Proposer workroots must be outside any git repository.
- H4 one recursion mode (sequential), selection and judge, end to end on AROS with a small local benchmark (tasks with a check command) — done (`h2_seq`, `h2_select`, `h2_diff`, `h2_lbench`, `h2seq`); 197 golden checks; k=2 end to end from QEMU (judge 3/3). Host and Dell runs hit the free model's usage limit and exercised the fallbacks.
- H5 parallel mode (`h2/h2_par.c`, `h2/h2par.c`), improvement-harness library (`h2/h2_lib.c`) and reports (`h2/h2_report.c`) done: golden-checked on the host and wired into `h2seq` (optional `--library`/`--domain` for the adopted-choice lesson store). JobBench, LAB and WorkBuddy-Bench stay on a host (containers); the Codex substrate is not ported.
- See `wiki/port/harness2-aros.md`.

### Phase 5 — Machine worker (≈6 weeks, parallel with 3–4)
- Identity: Ed25519 key in `ENVARC:OpenCode/machine.key`; join secret from host UI; name `^[a-z][a-z0-9-]{1,62}$`.
- Link: `oc_ws` → `oc_noise` (XX, AES-GCM, rekey every 2^20 messages) → frames (`0x00`/`0x01`, 65,518-byte pieces) → wire v3 JSON.
- fs: `stat list read write append move remove mkdir` with POSIX↔AROS path mapping, protection bits, `MAX_MESSAGE` limit.
- process: `start stdin attach kill release` via `SystemTags`/`CreateNewProc` + `PIPE:`; `kill` → `CTRL_C`; RC → exit code; replay buffer for `attach from`.
- Tooling defaults from contrib `gnu/` (coreutils, grep, sed, diffutils, patch, findutils, abc-shell).
- Autostart snippet in `S:User-Startup` (`Run <>NIL:`), `pr_WindowPtr = -1` to suppress requesters.
- **Exit**: host session edits and builds an AROS C project on AROS.
- Progress (2026-12-04): slice 1 done: `ocworker` joins, sends the hello and serves every file call (`ocore/src/oc_mfs.c`, POSIX to AROS paths); a model read and wrote files on the worker's disk on the host, QEMU and the Dell. Slice 2 (2026-12-04): processes: AmigaShell commands through `SystemTags()` in a runner process, output replay, Ctrl-C kills (`ocore/src/oc_mproc.c`); a model ran commands on QEMU and the Dell, and a timed-out background command was stopped. Peer links are refused (`parity/deviations/AR08`). Native toolchain (2026-12-04): gcc 16.2.0 and binutils 2.47 built from GNU sources with AROS diffs (`ci/nativegcc-*.sh`, `ci/patches/`) and installed in `SYS:Developer` on QEMU and the Dell; C builds pass on QEMU, the Dell twin and the Dell (`wiki/aros/native-gcc-toolchain.md`). Exit run passed (2026-12-04): on QEMU and the Dell a model fixed a planted bug in an AROS C project on the worker's disk, built it with the native gcc through the shell tool and ran it ("sum_to(10) = 55"). Rest of Phase 5 (2026-12-04): identity in `ENVARC:OpenCode/machine.key` (`ocworker - -` restarts); GNU tools cross-built (`ci/gnutools-build.sh`, 112 programs per SDK) and installed in `SYS:Developer/bin` on QEMU and the Dell, first in the worker's path; the shell stays AmigaShell because abc-shell faults after a few dozen commands (AROS issue, `wiki/aros/gnu-tools-on-aros.md`); boot autostart `dist/aros/ocworker-autostart` proven on QEMU (online 40 s after a reset) and installed on the Dell as machine "dell5" (online after a reboot once the server was up). See `wiki/port/phase5-worker.md`.

### Phase 6 — Updater and release pipeline (≈3 weeks)
- Feed `…/update/<channel>/aros-x86_64.json` {version, upstream_version, host_min, host_max, url, sha512, size, date, notes, sig}.
- Updater: check at start + daily; download; SHA-512 + Ed25519 (OpenSSL) verify; unpack to `OpenCode:Update/`; launcher swaps on next start; keep previous for rollback.
- CI release: upstream tag → ocgen → apidiff → build → tests → sign → `dev`; promote to `beta`/`stable`.
- Distribution: GitHub Releases; Aminet/AROS Archives `.lha` for stable.
- Progress (2026-12-04): slice 1 done. The feed is signed with Ed25519 per channel and target (`aros-x86_64`, `aros-x86_64-dell`) and served from GitHub Releases (`feed-<channel>/<target>.json`); the key is a local file, mode 600. `OCUpdate` checks, fetches, applies and rolls back. The app checks at start and daily, asks, downloads, and installs on restart: OCUpdate swaps the files in the program's folder (`Update/`, `Previous/`) rather than `OpenCode:Update/`, and no separate launcher is needed. `ci/release.sh` builds, tests, packages and signs, and publishes only with `--publish`. Proven on the host, QEMU (the app updated 0.8.0 to 0.8.1 and restarted) and the Dell (HTTPS to GitHub works). Slice 2 (2026-12-04): the app reads the server version (`/api/info`) and checks it against `OC_HOST_MIN`/`OC_HOST_MAX`; an update needing a newer host is not offered (`OCUpdate HOST=`). Archives are `-lh5-` (`tools/lha/lh5enc.c`, decoder in `oc_update.c`): 31.2 MB to 8.4 MB, proven on QEMU and the Dell. `ci/upstream.sh` is the upstream-tag job (apidiff, gen, tests, gates, optional signed dev release; no commit or publish). `ci/aminet.sh` makes the Aminet `.lha` and `.readme`. The build then moved to upstream v2.4.4 with `ci/upstream.sh` (0 bound breaks; tests, gates and AROS test programs on QEMU and the Dell pass). First release (2026-12-04): 0.8.1 published on the dev channel (GitHub pre-releases `v0.8.1`, `feed-dev`); the Dell updated 0.8.0 to 0.8.1 from GitHub over HTTPS, with OCUpdate and in the app (download, restart, new version answers ARexx). Settings are read from `ENV:` before `ENVARC:`. The upstream job runs daily from a systemd user timer (`ci/systemd/`). 0.8.1 promoted to beta (`feed-beta`) and stable (`feed-stable`; `v0.8.1` is a full release). Distribution through AROS contrib: a recipe in `dist/contrib/` builds from the release's source archive against contrib's curl, openssl and jansson (no update checks by default); catalogs are ISO-8859-1 for FlexCat. Built in an AROS tree (2026-12-05): OpenCode, ocworker, OCUpdate and both catalogs; on AROS built from that tree the app connected (`PASS desktop`). Found: every build needed a running TCP/IP stack at start (net.lib opened bsdsocket.library); fixed: no net.lib, the programs start without a stack and say so. The build moved to upstream v2.4.5 (2026-12-05; 15 additive, 0 breaking; tests and gates pass). 0.8.2 published on dev, beta and stable with its source archive (2026-12-05; `v0.8.2` is Latest). Contrib pull request opened (aros-development-team/contrib#97), waiting for review; the Aminet upload is set aside. See `wiki/port/phase6-updater.md`.

### Phase 7 — Hardening and v1.0 (≈4 weeks)
- 24 h soak, reconnect storms, 10k-part transcripts, AROSTCP stress, Mungwall build in CI.
- Crash capture via `bug()`/`RawPutChar` → serial; fuzz corpus in CI.
- AmigaGuide + HTML docs, Installer script, screenshots; v1.0.
- Slices: 1 large transcripts; 2 Zune transcript class and turn-end scans; 3 reconnect storms and AROSTCP stress; 4 Mungwall and crash capture; 5 fuzz corpus in CI; 6 24 h soak; 7 docs, installer, v1.0.
- Progress (2026-12-05): slice 1 done. `test_big` (10000 messages / parts) found two quadratic paths in the store; a message-id index and running part counts fixed them (Dell: 79680 ms to 1040 ms for 10000 messages). Slice 2 done: a turn end no longer scans the whole transcript (10000 turns: 10482 ms to 132 ms on the host); the Zune transcript at 10000 turns updates in 44.0 ms on the Dell (`trbig`). Slice 3 done: reconnect storms (chaos proxy, 300 s, 38 reconnects, 0 failed checks on QEMU and the Dell) found that a reconnect did not make the app read the shown session again (fixed: `oc_store_stale()`); AROSTCP refuses connects past about 54-60 sockets, so curl keeps at most 6 per task (`ocstress` 12800 requests, 0 bad). Slice 4 done: the AROS test programs pass under Mungwall on an ISO built from the AROS tree (the lane image does not boot with `mungwall`; run by hand, not yet in CI). Mungwall found ocore tasks still running after a program returned (its code is unloaded): tasks are now stopped at exit (`oc_task_on_exit`), and child processes no longer share the shell's output handle. Crash capture: a trap handler writes registers and a named backtrace to serial and `T:<name>.crash`, then shows the usual requester (`oc_crash_install`; OpenCode, ocworker, OCUpdate). Slice 5 done: ten fuzz targets (new: update feed, LHA archives, patches, views and forms, worker paths); the minimized corpus is committed and replayed in `make test`, and `ci/upstream.sh` fuzzes 60 s per target; nothing found in 120 s on all and 600 s on the new ones. Slice 6 done (2026-12-06): 24 h soak on QEMU and the Dell (app, oclive, drive.py; ocrexx prompts on the Dell): 0 failed checks, 0 drive errors, no leak (the Dell's fall equals its idle fall); QEMU lost 2 of 17227 WebSocket echoes, cause not found. Slice 7 (2026-12-07): `docs/OpenCode.md` becomes `OpenCode.guide` and `OpenCode.html` (`tools/docgen.py`); icons (`tools/mkicons.py`); `Install-OpenCode` with `OpenCode.install` for the AROS Installer 44 (43.3 copies nothing, so the script stops there); screenshots in `docs/screenshots/`; installed and run on QEMU (not on the Dell: its agent needs proto>=2). Version 1.0.0 built, tested and signed for both targets; published 2026-12-07 on the stable, beta and dev channels (`v1.0.0`), the recipe moved to 1.0.0 (it lacked `oc_aros_crash`; it now installs the guide) and then, as a port, from AROS Contrib (contrib#97, closed) to AROS Ports as `network/opencode` (aros-development-team/ports#28); then, after a maintainer review on contrib#97 asked for contrib with the sources in tree, back to contrib (ports#28 closed; new contrib pull request with in-tree sources next), and installed on the Dell in `SYS:Utilities/OpenCode` (`OCUpdate CHECK`: up to date). **Phase 7 complete.** See `wiki/port/phase7-hardening.md`.

## 5. Upstream-tracking procedure (steady state)

1. Bot detects new upstream tag (`opencode.ai/update/api/latest/cli` or GitHub tags).
2. Bump submodule → run `ocgen` → commit regenerated `ocore/gen/`.
3. `apidiff`: additive → auto-continue; breaking in bound endpoints/events → issue, `stable` stays on previous.
4. Build + tests (Linux, hosted AROS, QEMU vs live `opencode serve` of the same tag).
5. Publish `dev`; promote per policy. Target: AROS build within 48 h of an additive upstream release.
6. Monthly: port new upstream cli-rs client behaviours (events/store/follow) to `ocore-c`; update wiki.

## 6. Testing strategy

| Level | What | Where |
|---|---|---|
| Unit | arena, SSE parser, store, path mapping, Noise vectors, frames | Linux (ASan/UBSan) + hosted AROS |
| Fuzz | SSE, generated decoders, Noise frames, store, update feed, LHA, patches, views, worker paths; committed corpus replayed in `make test` | Linux libFuzzer (`ci/upstream.sh`) |
| Contract | replayed upstream sessions through `ocore-c` | Linux + hosted AROS |
| Conformance | machine worker vs upstream machine tests | Linux host + QEMU AROS |
| E2E | ARexx-scripted UI against live server | QEMU headless (never rely on `WaitTOF`) |
| Soak | 24 h session, `Avail` deltas | QEMU + real HW |

## 7. Milestones (team of 2–3)

| Milestone | Content | Week |
|---|---|---|
| M0 | Gate G0 | 3 |
| M1 | Foundations, ocgen v1, CI | 6 |
| M2 | ocore-c on AROS (G2) | 12 |
| M3 | Desktop MVP (alpha) | 18 |
| M4 | Machine worker beta | 12–24 (parallel) |
| M5 | Desktop parity (beta) | 26 |
| M6 | Self-update + automated upstream tracking | 29 |
| M7 | v1.0 | 33 |

## 8. Key risks ([details](wiki/port/risks-and-open-questions.md))

R1 generator coverage of 575 schemas / 105 events · R2 curl SSE/WS on AROS · R3 AROSTCP non-blocking-connect panic / IPv6 crash · R4 SDK ABI mismatch · R5 Zune UTF-8 rendering · R6 machine link is `experimental` · R7 no git on AROS · R8 no fork/PTY · R9 memory fragmentation · R10 upstream churn · R11 C memory safety (mitigated by arenas, fuzzing, sanitizers).

After Phase 0: R1, R2, R5 retired by passing spikes (generator covers all 575 schemas and 105 events; SSE 10 min and WebSocket pass; UTF-8 renders). R3 not seen (no tcp_output panic, IPv6 disabled). R4 handled by the frozen SDK and r12 gate. New: R12 Dell `Run` startup crash (cause found in Phase 1: no CLI for Run processes on the Dell; AROS-side fix pending).

## Release 1.0.1 (published 2026-12-30)

Why: the released 1.0.0 worker crashes AROS when started with the default stack, and cannot run commands with OpenCode 2.6.7. Both are fixed on `phase-2`.

- [x] Get an SDK for the `aros-x86_64` target (deleted by mistake on 2026-12-23). Rebuilt on 2026-12-30 from AROS commit 9c39558be3; the target builds with `make aros` and passes in QEMU: [the record](raw/port/2026-12-30-aros-x86_64-sdk-rebuilt.md). No backup of the SDK exists yet.
- [x] Test the app against OpenCode 2.6.7, then raise `OC_HOST_MAX` in `app/oc_version.h` (now 2.7.0). Done 2026-12-29 in QEMU: [the record](raw/port/2026-12-29-aros-against-2.6.7.md). The live test passed on the Dell on 2026-12-30; the app window and ARexx passed there later that day, `oclive` has not run there against 2.6.7: [the record](raw/port/2026-12-30-live-test-on-the-dell.md).
- [x] Version, date and `dist/notes/1.0.1.md`; both packages built, and installed, updated and run in QEMU on 2026-12-30: [the record](raw/port/2026-12-30-release-1.0.1-prepared.md).
- [x] The release signing key was lost; a new one was made on 2026-12-30 (owner's decision). People on 1.0.0 install 1.0.1 by hand.
- [x] Published on stable, beta and dev on 2026-12-30: [the record](raw/port/2026-12-30-release-1.0.1-published.md).
- [x] Before publishing: the owner copies `~/.config/opencode-aros/release-ed25519.key` to at least two places off this machine.
- [x] Publish only with the owner's OK.
- [x] 1.0.1 installed on the Dell; it reads all three public feeds and the app connects: [the record](raw/port/2026-12-30-release-1.0.1-on-the-dell.md).

## Release 1.0.2 (published 2026-12-30)

Why: the Connect window says why a connection failed and shows the whole address (commit 3ad8b7a).

- [x] Version, notes, both packages and the signed stable feed; update from the published 1.0.1, install, worker, ARexx and Connect window pass in QEMU: [the record](raw/port/2026-12-30-release-1.0.2-prepared.md).
- [x] Commit the version, then make the source archive.
- [x] Publish on stable, beta and dev, only with the owner's OK; then move the AROS Ports recipe to 1.0.2: [the record](raw/port/2026-12-30-release-1.0.2-published.md).
- [x] Update a real AROS machine (the Dell) to 1.0.2 from the public feed.

## Release 1.0.3 (published 2026-12-31)

- [x] ARexx LASTREPLY returns the whole reply (174e0a0); passes in QEMU, on the Dell and from real ARexx scripts.
- [x] Version, notes, both packages and the signed stable feed; update from the published 1.0.2, install, worker and ARexx pass in QEMU: [the record](raw/port/2026-12-31-release-1.0.3-prepared.md).
- [x] Commit the version, then make the source archive from that commit.
- [x] Publish on stable, beta and dev, only with the owner's OK; then move the AROS Ports recipe to 1.0.3: [the record](raw/port/2026-12-31-release-1.0.3-published.md).
- [x] Update the Dell to 1.0.3 from the public feed.

## Release 1.0.4 (published 2027-01-01)

- [x] OpenCode 2.7.0 reviewed and tested, `OC_HOST_MAX` raised to 2.8.0, waiting messages right after an undo; passes on Linux and both targets in QEMU: [the record](raw/port/2026-12-31-opencode-2.7.0.md).
- [x] Run on the Dell against 2.7.0: a real undo, the app and the worker pass; `test_app` not run there: [the record](raw/port/2026-12-31-opencode-2.7.0-on-the-dell.md).
- [x] Version, notes, both packages and the signed stable feed; update from the published 1.0.3, install, app, undo and worker pass in QEMU against 2.7.0: [the record](raw/port/2026-12-31-release-1.0.4-prepared.md).
- [x] The package itself run on the Dell from its own folder against 2.7.0: updater status, app, undo and worker pass: [the record](raw/port/2027-01-01-release-1.0.4-on-the-dell.md).
- [x] Commit the version, then make the source archive from that commit.
- [x] Publish on stable, beta and dev, only with the owner's OK; then move the AROS Ports recipe to 1.0.4: [the record](raw/port/2027-01-01-release-1.0.4-published.md).
- [x] Update the Dell to 1.0.4 from the public feed: [the record](raw/port/2027-01-01-release-1.0.4-published.md).
- [x] Find what keeps the folder ocworker was started from in use on the Dell: a lock leak in the Dell's AROS Shell, fixed upstream on 2026-11-26; no change on our side: [the record](raw/port/2027-01-01-stuck-folder-aros-shell.md).

## Release 1.0.5 (published 2027-01-01)

Why: a damaged event without an id crashed the client (commit a5845b0, two missing NULL checks in the store, regression test in `tests/unit/test_store.c`).

- [x] Version, notes and the guide's file names.
- [x] Version, notes, both packages and the signed stable feed; `make test`, both AROS builds, `aros_lint` 0 ERR and feed verification pass: [the record](raw/port/2027-01-01-release-1.0.5-prepared.md). QEMU update from the published 1.0.4 not done (manual lane procedure, not scripted).
- [x] Commit the version, then make the source archive from that commit.
- [x] Publish on stable, beta and dev, only with the owner's OK; then move the AROS Ports recipe to 1.0.5: [the record](raw/port/2027-01-01-release-1.0.5-published.md).
- [x] Update the Dell to 1.0.5 from the public feed: [the record](raw/port/2027-01-01-release-1.0.5-on-the-dell.md).

## 9. Decisions needed from you

1. Host deployment default (local Linux VM / LAN server / cloud via pairing).
2. Target AROS distributions: **decided 2026-12-22 — 64-bit ABIv1 only** (ABIv11 is no longer a target; see AGENTS.md). Which ABIv1 distributions (for example AROS.games 2.0) is still open.
3. ~~Release hosting and signing key custody.~~ Decided 2026-12-04: GitHub Releases; Ed25519 key in a local file (mode 600, outside the repository).
