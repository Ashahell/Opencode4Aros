# Knowledge Base Index

## opencode

Upstream OpenCode 2.x: architecture, protocol, clients, update feeds.

| Article | Summary | Updated |
|---------|---------|---------|
| [OpenCode 2.x Architecture](opencode/opencode-2-architecture.md) | Shared background service, package map, why the engine stays off AROS | 2026-12-02 |
| [HTTP API and Event Stream](opencode/http-api-and-event-stream.md) | openapi.json (162 paths), SSE `/api/event`, Basic auth, pairing, compat rules | 2026-12-04 |
| [Native Rust Client (cli-rs)](opencode/native-rust-client-cli-rs.md) | Upstream Rust client; behavioural reference for ocore-c (reuse dropped) | 2026-12-04 |
| [Machine Link Protocol](opencode/machine-link-protocol.md) | Noise XX worker protocol for remote fs/process tools | 2026-12-23 |
| [Update Feeds and Release Channels](opencode/update-and-release-channels.md) | opencode.ai/update Worker, channels, manifest format | 2026-12-02 |

## aros

AROS platform components available for the port.

| Article | Summary | Updated |
|---------|---------|---------|
| [AROS-contrib Components](aros/aros-contrib-components.md) | curl, openssl, jansson, sqlite, rust crates, MUI classes, git, SpiderMonkey, Node outside contrib mapped to needs | 2026-12-06 |
| [AROS Rust Toolchain](aros/aros-rust-toolchain.md) | [Outdated] Rust crosstool; not used (project is all C) | 2026-12-02 |
| [AROS Core: Zune and Libraries](aros/aros-core-zune-and-libs.md) | Zune classes and system libs mapped to desktop UI elements | 2026-12-04 |
| [Native gcc Toolchain on AROS](aros/native-gcc-toolchain.md) | gcc 16.2.0 + binutils 2.47 on QEMU and the Dell; vfork, path, stderr and stack pitfalls | 2026-12-06 |
| [GNU Tools on AROS](aros/gnu-tools-on-aros.md) | coreutils, grep, sed, diffutils, patch, findutils, abc-shell cross-built; C library gaps and fixes; AmigaShell use; abc-shell fault | 2026-12-06 |
| [LHA Archives for AROS](aros/lha-archives.md) | Own LHA writer (mklha.py, lh5enc.c) and reader (oc_lha_unpack): -lh0- and -lh5-, 31.2 MB releases to 8.4 MB, read by bsdtar and 7-Zip | 2026-12-04 |
| [Packaging a Program for AROS Contrib](aros/contrib-packaging.md) | contrib mmakefile recipe for OpenCode: %fetch of the release source, %build_prog against contrib curl/openssl/jansson, FlexCat needs ISO-8859-1 .ct files; 1.0.0: recipe lacked oc_aros_crash (link failure), now also installs OpenCode.guide; OpenCode goes to contrib with sources in tree (reply on #97; new PR next); maintainer review of #97 (sources in tree, catalogs) | 2026-12-08 |
| [Packaging a Program for AROS Ports](aros/ports-packaging.md) | AROS Ports tree (aros-development-team/ports) for software ported from outside: category/name layout, README/LEGAL/icons/SHA256SUMS, ports-<category>-<name> targets; OpenCode as network/opencode, PR ports#28 closed; back to contrib per the maintainer; a maintainer review of contrib#97 says Contrib with the sources in tree (no fetch), catalogs in catalogs/, generated strings.h and smaller fixes | 2026-12-07 |
| [bsdsocket.library and the TCP/IP Stack on AROS](aros/bsdsocket-and-tcpip-stack.md) | net.lib autoinit requester, per-task curl bases, OpenCode starts without a stack (oc_net_up), AROSTCP refuses connects past about 54-60 sockets (curl capped at 6 per task), starting AROSTCP by hand | 2026-12-05 |
| [aros-mcp: MCP on AROS](aros/aros-mcp.md) | JJDSNT's MCP library and server; mcpattach gives the OpenCode 2.4.5 engine AROS tools; pairing and TLS + Bearer work on the QEMU lane and the Dell; f5a7252's fixes (clear refusals, exit 10) hold; all five patches apply to 1.0.0; catalogs renamed german and dutch, request bodies wiped; the patched app passed the O8(b) bench 18/18 on the QEMU lane | 2026-12-08 |

## port

Decisions, process and risks for the AROS port.

| Article | Summary | Updated |
|---------|---------|---------|
| [Phase 1 Foundations](port/phase1-foundations.md) | Upstream pin v2.4.3, ocgen v1, replay/fuzz tests, apidiff, container, G0 conditions incl. Run root cause | 2026-12-02 |
| [Phase 2 Core](port/phase2-core.md) | ocore-c: store (oracle exact), SSE, network task, ocore.h, oc_local; AROSTCP window bug; store rename race; 1 h soaks clean on rtl8139 and fixed e1000 (R14); Dell crash from struct Task layout (R15); oc_ws WebSocket; G2 passed | 2026-12-05 |
| [Phase 3 Desktop](port/phase3-desktop.md) | Zune desktop: portable view and controller, transcript class, session list, prompt, abort, permissions, pickers, commands, history, forms, @files, pairing, click-to-toggle tool cards, incremental layout, folders; complete; exit run passed on the Dell and QEMU; the connect window says why a connection failed | 2026-12-30 |
| [Phase 4 Desktop Parity](port/phase4-parity.md) | Changes viewer (unified/side by side) with revert, file browser, session search, status window (MCP, providers, plugins, usage, git), ARexx port, menus, clipboard, real model shown, framed prompt box, model and agent picks saved per server, maximized window, drop-downs sized and closing on focus loss, keys, plugin updates, worktrees, session tabs, application.library notifications, file drop, Dutch and German catalogs, Zune theming, deviation notes; complete on QEMU and Dell; LASTREPLY returns the whole reply, 65535-byte limit (fixed 2026-12-31, also run from real ARexx scripts on the Dell); why the app's folder can stay "in use" (AROS's notification server) | 2027-01-01 |
| [Phase 5 Machine Worker](port/phase5-worker.md) | AROS machine worker `ocworker`: Noise link, hello, file calls with POSIX to AROS paths, AmigaShell commands with break kills, keepalive; a model read, wrote and ran commands on QEMU and Dell; exit run passed: a model fixed, built (native gcc) and ran a C project on both; identity in ENVARC:, GNU tools first in the path, boot autostart; why its folder stays in use on an older AROS Shell | 2027-01-01 |
| [Phase 6 Updater and Release Pipeline](port/phase6-updater.md) | Signed update feed on GitHub Releases (Ed25519, per channel and target), OCUpdate check/fetch/apply/rollback, in-app check and restart install, server version range checks, -lh5- archives, ci/release.sh, ci/upstream.sh (daily timer), ci/aminet.sh; 0.8.1 published on dev, Dell updated from GitHub; 1.0.0 published on all channels and installed on the Dell (its agent needs single, retried commands); 1.0.1 published with a new signing key, runs on the Dell | 2027-01-01 |
| [Phase 7 Hardening](port/phase7-hardening.md) | Slices toward v1.0; slice 1: test_big found quadratic store paths at 10000 messages/parts, fixed with a message-id index (Dell 79680 ms to 1040 ms); slice 2: turn-end scan bounded, Zune transcript at 10000 turns updates in 44.0 ms on the Dell; slice 3: reconnect storms found the shown session not read again after a reconnect (oc_store_stale), AROSTCP socket ceiling, ocstress 12800 requests 0 bad; slice 4: Mungwall found tasks outliving their program (stopped at exit now) and a shared shell output handle; crash reports to serial and T:; slice 5: ten fuzz targets, committed corpus replayed in make test, fuzzing in the upstream job; slice 6: 24 h soak, 0 failed checks on both, no leak, 2 of 17227 WebSocket echoes lost on QEMU; slice 7: AmigaGuide and HTML guide from one source, icons, Install-OpenCode (needs Installer 44; 43.3 copies nothing), 1.0.0 published, headed back to contrib with sources in tree (ports PR 28 closed) and on the Dell; the live test that hung the Dell: a 194856-byte stack frame in the test, not the app | 2026-12-30 |
| [Harness² on AROS](port/harness2-aros.md) | Port plan for Harness² (recursive harness improvement) in C on the OpenCode client; H1-H5 complete: tree, substrate, prompts, context, ledger, proposer, sequential and parallel recursion, selection, judge, improvement-harness library and reports; golden-tested and run end to end from AROS | 2026-12-10 |
| [Harness² safe dispatch](port/harness2-safe-dispatch.md) | Running Harness² on a real repo: h2dispatch.sh clones it into a fresh workspace, sandboxes a private OpenCode server (bubblewrap, only the workspace writable), returns a patch; h2run refuses overwrites, fences and cleans up; user-bus escape closed; on phase-2 since 7985c80; `--vm LANE` boot broker (unsandboxed, grant- and ledger-checked, lane stopped on exit/signal) on branch claude/h2-vm-broker | 2026-12-10 |
| [Gate G2 Report](port/gate-g2-report.md) | G2 passed: 1 h soaks on QEMU and the Dell, 674 checks 0 failed, ws all echoed; Dell Avail slope matches idle | 2026-12-03 |
| [Gate G0 Report](port/gate-g0-report.md) | G0 passed with conditions; spike evidence, size, carry-over items | 2026-12-02 |
| [Phase 0 Results](port/phase0-results.md) | Spike outcomes on QEMU and the Dell; pthread, curl and SDK fixes | 2026-12-02 |
| [The OpenCode Engine on Node 22 (E0)](port/engine-on-node22.md) | Upstream's v2.4.5 Node bundle on Node 22.23.1: Promise.try shim (client-MCP attach fails without it), minimal natives node-pty and ripgrep, about 490 MB peak at start, 200 model turns and 1 h drive.py with no growth, --jitless fails on WebAssembly; GE0 passed | 2026-12-06 |
| [OpenCode for AROS — Architecture (final)](port/architecture-final.md) | Host engine + all-C AROS client: Zune desktop, ocore-c, machine worker (ocworker), OCUpdate. Engine (opencode serve) runs on a host; AROS connects over HTTP/SSE. Chromium/Node path (E1–E6) not pursued. | 2026-12-09 |
| [OpenCode AROS Workbench icon](port/aros-icon.md) | 46x46 Workbench tool icon drawn with Pillow (terminal screen, `</>` brackets, `>` prompt), joined with SDK ilbmtoicon. Category decision (network vs devel) documented; pending contrib/ports destination. | 2026-12-09 |
| [Blood on AROS](port/blood-on-aros.md) | Branch `blood` aims at a Blood client with minimal C, and stays separate; `phase-2` and releases stay in C; our fork of Blood 0.0.27 has an ABIv1 target (single task, no files or network yet) that builds programs and C-callable libraries, tested in QEMU only; spike s16: the diff module twin equals the C (101287 inputs, 0 differences), as fast or faster on AROS (0.76 to 1.01 times), slower on Linux (1.01 to 1.53 times); spike s17: the event-stream parser twin equals the C (140988 streams, 0 differences), faster only because it searches in bulk, and works inside a test build of the app in QEMU; branch `blood`: `make BLOOD=1` builds the app with the diff, parser and update unpacker under one lock, tested in QEMU on both targets (the first two also once on the Dell); spike s18: files, a window and a callback straight from Blood, no C of our own; spike s19: API types generated in Blood match the C, and the C ones are not in the product, so 14425 lines of C are left to port; clang 23.1.5 warning for the build host | 2027-01-01 |
| [Porting Strategy](port/porting-strategy.md) | Host engine + all-C AROS stack: Zune desktop, ocore-c, machine worker | 2026-12-29 |
| [All-C Client Design](port/c-client-design.md) | ocgen OpenAPI→C generator, ocore-c modules, AROS C constraints | 2026-12-02 |
| [Upstream Tracking](port/upstream-tracking.md) | CI build loop, the checked list of API the client uses, and on-AROS self-update loop; OpenCode 2.7.0 reviewed and tested 2026-12-31, on the Dell too (host range up to, not including, 2.8.0) | 2026-12-31 |
| [Risks and Open Questions](port/risks-and-open-questions.md) | Ranked risks with Phase 0 probes | 2026-12-30 |
