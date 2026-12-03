# Gate G2 Report

> Sources: project soak runs, 2026-12-03
> Raw: [Phase 2 log](../../raw/port/2026-12-02-phase2-log.md)
> Updated: 2026-12-03

## Verdict

**G2 passed.** `ocore-c` ran a full hour against a live `opencode serve` on both AROS lanes, the QEMU image and the real Dell, under constant load from `drive.py`. Every store check matched the server. Every line sent over the PTY WebSocket came back. Free memory held steady on QEMU. On the Dell it fell a little each minute, but an idle control run with no oclive shows the same slope, so the drift belongs to the machine, not to `ocore-c`.

## Criteria

| Criterion | QEMU (e1000, fixed driver) | Dell E6320 (`make aros-dell`) |
|---|---|---|
| 1 h live soak | 3600 s, `drive: 898 bursts, 5382 operations, 0 errors`; `events=5444`, `reconnects=0 overflows=0` | 3600 s, `drive: 897 bursts, 5376 operations, 0 errors`; `events=5438`, `reconnects=0 overflows=0` |
| Store matches server | `checks=674 failed=0` | `checks=674 failed=0` |
| WebSocket (PTY echo) | `ws: 717 of 717 lines echoed, 0 failed` | `ws: 719 of 719 lines echoed, 0 failed` |
| `Avail` delta stable | Moves in steps; `live-delta=-111776`; `after-free=2072646304` is above `first=2071829440` | Falls each minute: `live-delta=-1687920`. Idle control (no oclive) over 600 s: `4087146336` to `4086876016`, the same per-minute fall |

A store check compares the local store with a fresh fetch from the server once the event stream has been quiet. A difference counts as a failure only if it shows up in two quiet checks in a row (an event may still be in flight).

## Supporting runs

- **Fuzzers**, 300 s each, no crash: event (`Done 52161899 runs`), link, decode, sse, store.
- **AROS unit programs**: 6/6 on QEMU and 6/6 on the Dell (`PASS rt: 1016 checks`, `PASS replay: 302 checks`, `PASS sse: 134 checks`, golden, noise, store).

## Notes

- The Dell agent stops waiting for a synchronous command after about 900 s and drops its output, so the first Dell hour was lost. Long runs now write to `RAM:` and the result is read afterwards.
- The idle control's first sample is higher than the soak's `after-free=4079808096`, so the memory oclive used was given back. The slow fall that remains comes from the idle system. Its source is not pinned down; the spike agent is the likely candidate.
- Two SDK layouts are still needed (R15) until the QEMU image moves past `21200a1a87`.

## See Also

- [Phase 2 Core](phase2-core.md)
- [Gate G0 Report](gate-g0-report.md)
- [Risks and Open Questions](risks-and-open-questions.md)
