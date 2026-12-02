# Gate G0 Report

> Sources: project spike runs, 2026-12-02
> Raw: [Phase 0 spike log](../../raw/port/2026-12-02-phase0-spike-log.md)
> Updated: 2026-12-02

## Verdict

**G0 passed, with conditions.** All seven spikes are green, or green with a documented workaround, on at least one AROS lane. Every spike that runs on AROS also passes on real hardware: a Dell E6320 with ABI v1 SMP, e1000 networking and Kickstart 51.51. The all-C design holds and Phase 1 can start. Four Phase 0 items were not done as written; they carry over to Phase 1 as conditions (see below).

## Spike results

| Spike | Result | Evidence |
|---|---|---|
| S0.1 Toolchain | Green, with a deviation | clang 20 with AROS ABI v1 (`--target=x86_64-unknown-aros -mcmodel=large -mno-red-zone`). The library base is passed as the last C argument, and the r12 count is 0. jansson 2.14.1, OpenSSL 4.0.1 and curl 8.21.0 are cross-built by `ci/build-deps.sh`. The SDK is frozen in `build/sdk`. There is no Docker container yet. |
| S0.2 HTTP + auth | Green, HTTP only | Typed decode of the server info; a wrong password gets status 401. Passes on QEMU and the Dell. HTTPS has not been run. |
| S0.3 SSE | Green on the Dell | 10 minutes, `frames=9 heartbeats=41 decoded=9 unknown=0 bad=0`, with `first=server.connected`, and the stream stops on time. QEMU has only a 30-second run. |
| S0.4 WebSocket | Green | pty echo works on QEMU and the Dell. |
| S0.5 ocgen | Green | The generator reads 575 schemas, 201 operations and the 105 `V2Event` variants. It emits 1014 C types (35300 lines), which compile for Linux and AROS. |
| S0.6 Noise | Green | Matches the snow vectors and upstream's link-v1 transcript byte for byte. On the Dell, the live link with join and reconnect is welcomed. On QEMU it is slow (rtl8139 + slirp). |
| S0.7 Zune transcript | Green | A custom Area class streams Markdown in 5-byte chunks: `577/577 bytes ... 117 draws, codesets=yes(ISO-8859-1 + Euro)`, using Vera outline fonts. Passes on QEMU and the Dell (started directly). |

## Size

The probe client links curl, OpenSSL, jansson and the generated code. Its text segment is 5895750 bytes. The Zune transcript test is 43200 bytes.

## Workarounds now part of the design

- **No libpthread.** On the guest, `stdc.library` may lack `__stdc_set_taskexit`, which libpthread calls before `main`. `oc_aros_tls.c` supplies the pthread calls curl needs.
- **curl on AROSTCP.** `SO_NOSIGPIPE` is disabled. Sockets stay non-blocking: with blocking sockets, `CURLOPT_TIMEOUT` never fires.
- **Pinned SDK.** The SDK is frozen inside the project, because shared trees get rebuilt by other projects.
- **Server flag.** The server needs `OPENCODE_FLAGS=machines` for machine links.
- **Matched allocators.** Free text with the allocator that made it; the S0.7 crash was a mismatched free in the test itself.

## Conditions carried into Phase 1

> **Status: Outdated** (2026-12-02): Phase 1 resolved conditions 2–4 and found the cause of condition 1 (the Dell's dos/shell starts `Run` processes without a CLI, so the C startup takes the Workbench path). See [Phase 1 Foundations](phase1-foundations.md). The S0.5 counts below (575 schemas, 201 operations) came from a dev snapshot; v2.4.3 has 561 schemas and 195 operations.

1. **Run startup crash (Dell).** When started with `Run`, programs built with our toolchain crash in exec `Remove()` before `main`. Run directly, they work. This must be understood before any detached task or Workbench launch.
2. **HTTPS.** Run S0.2 over TLS against a host with a real certificate (OpenSSL 4 CA bundle in `ENVARC:SSL`).
3. **QEMU lane.** Switch to e1000 as the plan says, then rerun the 10-minute SSE run and the live link on QEMU.
4. **Toolchain container.** Package `ci/` together with the frozen SDK as the CI container (Phase 1 step 2).
5. **Cosmetic.** Underscores in the Vera Mono code block do not show.

## See Also

- [Phase 0 Results](phase0-results.md)
- [Phase 1 Foundations](phase1-foundations.md)
- [Risks and open questions](risks-and-open-questions.md)
- [All-C client design](c-client-design.md)
