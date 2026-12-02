# Phase 1 Foundations

> Sources: project work log, 2026-12-02
> Raw: [Phase 1 work log](../../raw/port/2026-12-02-phase1-log.md)
> Updated: 2026-12-02

## Summary

Phase 1 delivers the base that every later phase builds on:
- upstream pinned as a submodule;
- the generated C protocol layer (ocgen v1), checked by golden tests, replay of real server traffic and fuzzing;
- the API diff tool;
- AROS cross-build, packaging and test runners;
- a toolchain container.

All Gate G0 conditions except the cosmetic one are resolved or understood.

## Upstream pin

- `upstream/` is OpenCode tag v2.4.3 (commit 4e517ca), shallow.
- The spec is `upstream/packages/protocol/openapi.json`: 561 schemas, 195 operations, 159 paths, 105 V2Event variants.
- The Phase 0 spec copy with 575 schemas came from dev commit 47fd6e9, not from v2.4.3. It was removed; the generator now reads only the submodule.

## ocgen v1

- From v2.4.3 it generates 1042 C types: 850 struct, 66 enum, 44 union, 56 alias, 20 opaque, 6 array.
- Encoders start from the decoded raw JSON, so unknown fields survive a round trip.
- Operations get path, query and header parameters. Query parameters use deepObject flattening (`name[prop]`).
- Request bodies can be typed or raw octet-stream; responses can be typed or bytes.
- One `oc_ops[]` table lists every operation.
- Nested arrays are supported, and recursive types are held by pointer.
- The manifest records `upstream_tag` and `spec_sha256`.
- `make gen-check` fails when the checked-in `ocore/gen` or the golden output differs from what the generator produces.

## Tests

| Test | What it covers | Result |
|---|---|---|
| test_rt | runtime: arena, decode helpers, number encoding | 1016 checks PASS |
| test_golden | generated code for `tests/ocgen/mini-openapi.json` | 32 checks PASS |
| test_noise | Noise XX against upstream vectors and link transcript | PASS |
| test_replay | 57 recorded interactions from `opencode serve` 2.4.3: 49 typed responses, 31 events (0 unknown), end-to-end replay | 302 checks PASS |
| fuzz_event, fuzz_decode, fuzz_link | libFuzzer, ASan, UBSan | clean (after fixing two float→int overflows) |
| tools tests | apidiff, mklha | OK |

- Fixtures are recorded by `make record` against a throwaway server with its own HOME. They are scrubbed: paths, password, port, kernel release and host name are replaced.

## apidiff

- `make apidiff OLD=...` lists changes as additive, breaking, or "bound" (breaking for an operation or event in `tools/apidiff/bound.txt`). It exits with 1 when a bound item breaks.
- v2.4.2 → v2.4.3 has 1 bound break: the `data` field of V2Event `server.connected` changed from any to object.
- v2.4.3 → dev da379d2b has 0 bound breaks.

## AROS build and runners

- `make aros` builds `libocore.a` and the 4 test programs. It then gates: r12 count 0 and no libpthread.
- `make lha` packages them as `ocore-tests-v2.4.3.lha`.
- `ci/aros-test.sh` runs the programs through the spike agent. They pass 4/4 on QEMU and on the Dell.
- There is no hosted-AROS runner on this machine yet.

## Toolchain container

- `ci/container.sh build` makes the image `oc-aros-toolchain:<freeze date>` from the frozen SDK and the deps. It uses an Arch base, because the SDK host binaries need GLIBC_2.44.
- `ci/container.sh make TARGET...` runs make with the repository mounted.
- Inside the container, `make test` and `make aros` pass. The binaries built there pass 4/4 on QEMU.
- The frozen SDK was not fully self-contained:
  - Seven host tool links pointed into the shared Vulkan4Aros tree. They are now relative.
  - `collect-aros` has the shared tree's `ld.lld` and SDK lib paths compiled in. The container maps those paths onto its own copies.
  - On the host, links still use the shared tree's `ld.lld`.

## G0 conditions

| Condition | Status |
|---|---|
| HTTPS | Done. The Dell fetched https://opencode.ai/update/api/latest/cli with certificate verification. A wrong CA is refused (curl=60). |
| QEMU on e1000 | Done. Tested over a second NIC (e1000, net1): server.info and 401, WebSocket, and machine link join/reconnect pass. The 10-minute SSE soak passes (404 frames, bad=0) while 400 burst requests ran. |
| Toolchain container | Done (see above). |
| Dell `Run` crash | Root cause found (see below); the AROS side still has to fix it. |
| Underscores in Vera Mono | Open, cosmetic. |
| `OPENCODE_FLAGS=machines` | A requirement on the server side; documented. |

### Dell `Run` crash

- A probe with no startup code (`spikes/s10-run/runprobe.c`) shows the cause. On the Dell, a process started by `Run` has `pr_CLI = 0`. Started directly, it has a CLI.
- The C startup (`__startup_fromwb`) treats a missing CLI as a Workbench start. It then waits for and uses a WBStartup message that never arrives, which crashes in exec `Remove()` before main.
- The fault is in the Dell's dos/shell, not in the Run command:
  - QEMU's Run 41.3 shows the same `cli=0` on the Dell.
  - On QEMU, Run gives a CLI.
- `__nowbsupport = 1` does not remove the Workbench path with this toolchain.
- Until AROS is fixed, our tools are started directly. Detached tasks will be created by our own code, not by `Run`.

## See Also

- [Gate G0 Report](gate-g0-report.md)
- [All-C Client Design](c-client-design.md)
- [Upstream Tracking](upstream-tracking.md)
- [Risks and Open Questions](risks-and-open-questions.md)
