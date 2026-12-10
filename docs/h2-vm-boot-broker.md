# Harness² with VMs: a host-side boot broker for `h2dispatch.sh`

**Status:** built on branch `claude/h2-vm-broker` (2026-12-10), fake-lane tested; no real boot yet.
See "As built" at the end for where the implementation departs from this design.
**Owner decision it implements:** Harness² stays sandboxed; VM boots happen outside
the sandbox, on request, under the owner's boot grant.

## Problem

`tools/h2/h2dispatch.sh` runs OpenCode in bubblewrap so a run cannot write outside its
clone or escape through the user bus (see `wiki/port/harness2-safe-dispatch.md`). That is
exactly what a guest round needs, so lane-booting work cannot run under Harness² today
(Kitty's owner decision 2026-12-10: M2b ran as a plain `opencode run`).

What a Kitty lane boot (`~/Work/Kitty/tests/aros/lane_run.sh`) needs, against what the
sandbox gives:

| Lane boot needs | Inside `h2dispatch.sh` | Source line |
|---|---|---|
| `systemd-run --user` / `systemctl --user` (QEMU runs as unit `l0025-qemu`) | blocked: `/run/user/<uid>` is a tmpfs, system bus socket covered | `h2dispatch.sh:122-123` |
| `/dev/kvm` (launcher refuses TCG) | absent: `--dev /dev` is a minimal devtmpfs | `h2dispatch.sh:126` |
| writes under `~/Work/lanes/l0025/` (boot records, serial, spool) | read-only: only `R` is writable | `h2dispatch.sh:126` |
| TCP 9099/9100 (spike server; guest dials 10.0.2.2:9099) | reachable: network is not unshared | `h2dispatch.sh:126-127` |

Do NOT widen the sandbox. Re-opening the user bus re-opens the escape fixed in `c1a1fd6`
(`systemd-run --user` starts a process outside the sandbox), and `/dev/kvm` plus a writable
lane dir is most of a host.

## Design

A small **broker** runs unsandboxed, as the user, for the life of one `h2dispatch.sh` run.
The sandboxed session only *asks*; the broker owns the lane.

1. **Started by `h2dispatch.sh`** when a new `--vm LANE` option is given; stopped (and the
   lane stopped) on exit, including on error/signal. Without `--vm` nothing changes.
2. **Request channel:** a directory inside the run root that the sandbox can write, e.g.
   `R/vm/req/`. The session writes one request file per boot; the broker answers in
   `R/vm/res/<id>/`. Files, not a socket: no new listening port, nothing for the sandbox to
   reach but its own tree, and every request is on disk for the review.
   Request shape (JSON): `{"id": "...", "lane": "l0025", "reason": "...", "pkg": "<path
   under R/ws/repo>", "steps": [...]}` — `pkg` and every path are resolved with
   `realpath` and refused unless under `R/ws/repo`.
3. **Grant and ledger stay the owner's.** The broker reads the same authorization the
   project's own runner reads (for Kitty: `BOOTS GRANTED` / `LANE` in the dispatch prompt and
   `build/m2/boots.txt`) and refuses past the grant, before any boot. Prefer delegating to the
   project's runner (`tests/aros/lane_run.sh <lane> <outdir>`) with outdir inside the clone,
   so the grant check, ledger line, D41 ledger-match check, deploy, prelude and fetch are the
   project's own code, not a second copy. A boot through the broker must leave the ledger
   exactly as a hand-run `lane_run.sh` boot does (a boot record the ledger does not count
   breaks every later run with "ledger mismatch").
4. **Results come back as files** in `R/vm/res/<id>/` (rc, outdir listing, the runner's log)
   and in the clone's outdir, so the session reads them and they also land in
   `changes.patch` / `--harvest` for review.
5. **One boot at a time, queued.** Harness² runs several candidates; each may ask. The broker
   serialises (one lane = one QEMU) and refuses, with a reason file, anything beyond the grant.
   A request also carries a wall-clock limit; on expiry the broker stops the lane.
6. **Kitty specifics:** `lane_run.sh` hard-codes `KR` from its own path and requires outdir
   under `$KR/build/m2/`. Under Harness² the runner must be the CLONE's copy
   (`R/ws/repo/tests/aros/lane_run.sh`), so outdir is under the clone; its ledger
   (`build/m2/boots.txt`) is then the clone's — decide whether the broker appends the same line
   to the real repo's ledger (recommended: yes, the grant is a real-world budget) and say so
   in the run's `status.txt`.

## Done when

- `h2dispatch.sh --vm l0025 ...` exists; without `--vm` behaviour is byte-identical.
- The sandbox self-check still requires a write outside `R`, a user-bus call and a credential
  read to FAIL, also with `--vm` (extend `tests/tools/h2dispatch_test.sh`).
- A fake-lane test (stub launcher, as `lane_run.sh --dry-boot` / `LR_STUBS` does) proves:
  a request boots once; a second past the grant is refused with nothing booted; a path outside
  the clone is refused; the lane is stopped on exit and on SIGTERM; the ledger gains exactly
  one line per boot.
- One real boot only with the owner's explicit go-ahead (it spends a boot from the grant).
- Wiki: a section in `wiki/port/harness2-safe-dispatch.md` plus a log entry.

## Reference: a hand-run boot that worked (2026-12-10)

Kitty `tests/aros/lane_run.sh l0025 build/m2/boot8` (grant raised 7→8 by the owner): exit 0,
every per-binary rc=0 with the deliberate `h2_flip` rc=1, `dead.txt` empty, and
`build/m2/s_h7_guest.sh build/m2/boot8` → `CENSUS h7 pass=62 fails=0 blocked=0`, `H7 PASS`.
That is the behaviour the broker must reproduce from inside a Harness² run.

## As built (2026-12-10)

- `tools/h2/h2dispatch.sh --vm LANE [--vm-no-ledger-mirror]`; the broker is `tools/h2/h2vmbroker.py`
  (configuration by `H2_VM_*` variables, defaults for Kitty l0025).
- **The runner does not run on the clone.** The session can write the clone while the unsandboxed
  runner works in it (a `build/m2` swapped for a symlink turns `rm -rf "$PKG"` into a delete
  outside), and can edit the runner or the Makefile it calls. So: the runner runs on a private
  snapshot of the clone; the runner and `aros-env.sh` are pinned (refused if changed); a symlink
  leading out of the snapshot is refused; `make` is routed back into the h2dispatch sandbox by a
  PATH shim. Results come back as `R/vm/res/<id>/out`, not in the clone's outdir.
- `pkg` and `paths` are checked and recorded; `steps` and `reason` are recorded only. The project's
  runner decides what a boot does. Unknown fields are refused.
- The ledger: the broker keeps its own copy (from the clone's `build/m2/boots.txt`, so dispatch with
  `--copy build/m2/boots.txt --copy build/m2/baseline.done`), counts the larger of it and the real
  repo's ledger against the grant, and appends each boot's line to the real ledger by default
  (owner's decision 2026-12-10, as recommended above); `--vm-no-ledger-mirror` opts out, with a
  WARNING in `status.txt` that the next hand-run boot will stop with "ledger mismatch".
