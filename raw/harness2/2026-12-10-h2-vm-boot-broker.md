# Harness² VM boot broker (`h2dispatch.sh --vm`)

> Source: project work log (this repository), branch `claude/h2-vm-broker`; design in
> docs/h2-vm-boot-broker.md
> Collected: 2026-12-10
> Published: 2026-12-10

A Kitty guest round needs `systemctl --user`, `/dev/kvm` and writes under `~/Work/lanes/l0025/`;
the `h2dispatch.sh` sandbox gives none of them, on purpose (the user-bus escape, `c1a1fd6`). The
owner's decision: leave the sandbox as it is and boot from outside it, on request.

Built: `h2dispatch.sh --vm LANE [--vm-no-ledger-mirror]` starts `tools/h2/h2vmbroker.py` after the
sandbox self-check, unsandboxed, beside the run. The session writes `R/vm/req/<id>.json`; the
broker answers in `R/vm/res/<id>/` (`status`, `reason.txt`, `runner.log`, `ledger-new.txt`,
`out/`, `rc` last). Per request: id, lane and paths checked (out under `build/m2` of the clone,
every path inside the clone after `realpath`, unknown fields refused); the owner's grant
(`BOOTS GRANTED`/`LANE` in the dispatch prompt) against the larger of the broker's ledger and the
real repo's; a private snapshot of the clone, refused if a symlink leads out of it or if a pinned
file changed (the runner and `aros-env.sh`: they run unsandboxed); the project's own runner on the
snapshot with `make` routed back into the sandbox through a PATH shim; a wall-clock limit; the lane
stopped after every request, on the session's exit, on SIGTERM and if h2dispatch goes away.

Two departures from the design, both found while building it:
- The design runs the clone's runner on the clone. The session can write the clone while the
  unsandboxed runner works in it (swap `build/m2` for a symlink and the runner's `rm -rf "$PKG"`
  deletes outside), and can edit the runner itself, or the Makefile it calls, to run anything
  outside the sandbox. So the runner runs on a snapshot only the broker can write, the runner is
  pinned, and `make` runs sandboxed. The outdir comes back as `R/vm/res/<id>/out`, not in the clone.
- All writes into `R/vm` go through directory descriptors opened without following symlinks.

Without `--vm` the output is identical to the `phase-2` script's (compared on one run: every file
the same except for the random `h2ws.XXXXXX` name). Tests: `tests/tools/h2vm_test.sh` (29 checks,
fake lane, stub runner/launcher/stop, no QEMU) and six new cases in `tests/tools/h2dispatch_test.sh`
(a write, user-bus or credential hole stops the run with and without `--vm`, before the broker
starts). Mutations checked: without the make shim the sandbox check on make fails; with a stop
command that does nothing four lane-stop checks fail.

Ledger, the owner's decision (2026-12-10): the broker appends each boot's ledger line to the real
repo's ledger by default (the grant is a real budget; a real ledger behind the lane's boot records
makes Kitty's next hand-run boot stop with "ledger mismatch"). `--vm-no-ledger-mirror` opts out, and
`status.txt` then warns that the next hand-run boot will stop with "ledger mismatch". No real boot was
made (Kitty's grant is 8 of 8 used; a boot needs the owner's go-ahead).
