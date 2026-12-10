# Harness² safe dispatch

> Sources: project work log, 2026-12-10; google-research/harness2 (jb_opencode_runner.py)
> Raw: [Harness² safe dispatch](../../raw/harness2/2026-12-10-h2-safe-dispatch.md); [The user-bus escape](../../raw/harness2/2026-12-10-h2-sandbox-bus-escape.md); [Merged into phase-2](../../raw/harness2/2026-12-10-h2-safe-dispatch-merge.md); [phase-2 pushed at f922a4b](../../raw/harness2/2026-12-10-phase-2-push-f922a4b.md); [phase-2 pushed at fbb33d7](../../raw/harness2/2026-12-10-phase-2-push-fbb33d7.md); [VM boot broker](../../raw/harness2/2026-12-10-h2-vm-boot-broker.md)
> Updated: 2026-12-10

## Summary

Running Harness² on a real repository goes through `tools/h2/h2dispatch.sh`, never through
`h2run` pointed at the repository. The dispatch clones the repository into a fresh workspace,
runs a private OpenCode server in a bubblewrap sandbox where only that workspace is writable, and
hands back a patch to review and apply. `h2run` itself now refuses to overwrite anything and
cleans up what it installed.

## Four holes, four fixes

- **Overwrite.** `h2run` replaced whatever was in WORKSPACE, a repository's own `AGENTS.md`
  included. It now reads every target first and refuses (exit 10, nothing written) when a file
  would change existing content or leave the workspace, refuses a WORKSPACE inside a git project
  but not its root, and removes exactly the files it created after the run (`keep=1` keeps them).
- **No fence.** `h2run` now writes the reference's `opencode.json` fence: `external_directory`
  denied except the workspace.
- **The fence stops tools, not shells.** In a live run the write tool was denied but a shell
  `printf … > /home/miller/Work/h2-escape.txt` succeeded. The sandbox closes this: the shell got
  `Read-only file system`. The credential stores are hidden too, so a session cannot read the
  password of the user's unsandboxed OpenCode servers and drive them instead.

- **The user bus.** The first sandbox left `/run/user/<uid>/bus` reachable, and
  `systemd-run --user` started a command outside it (a test file appeared in the home
  directory). `/run/user/<uid>` is now a tmpfs and the system bus socket is covered; the
  self-check requires `systemd-run --user --quiet --wait true` to fail. Live, the agent got
  `Failed to connect to user scope bus via local transport`.

The reference avoids the first hole by construction (a fresh `/tmp/hevo_ws` workspace per run,
deleted afterwards) and has the third one as well: its fence is the same permission.

## Using it

```sh
make build/host/h2run
tools/h2/h2dispatch.sh --repo ~/Work/Kitty --tree TREE --task task.md --out OUT \
    [--wip] [--copy Docs] [--harvest build/m2] [--env NVIDIA_API_KEY] -- model=opencode/big-pickle secs=3600
git -C ~/Work/Kitty apply OUT/changes.patch     # after reviewing it
```

The sandboxed server starts with fresh state: free `opencode/*` models work as they are; another
provider needs its key passed with `--env`. The patch is against the staged state, so with
`--wip` it applies on top of the working tree as it was.

## VM lanes: the boot broker (`--vm`)

A guest round boots a VM lane (Kitty: `tests/aros/lane_run.sh l0025 OUT`), which needs
`systemctl --user`, `/dev/kvm` and writes under `~/Work/lanes/` — everything the sandbox takes
away. The sandbox stays as it is; `--vm LANE` adds `tools/h2/h2vmbroker.py`, which runs
unsandboxed beside the run and boots only when asked (design: `docs/h2-vm-boot-broker.md`).

- **Asking.** The session writes `R/vm/req/<id>.json` (`{"id", "lane", "out", "reason",
  "timeout"}`; the task text says how). The answer is `R/vm/res/<id>/`: `status`
  (booted, refused, timeout, stopped, failed), `reason.txt`, `runner.log`, `ledger-new.txt`, `out/`
  (the runner's outdir) and `rc`, written last. Requests are served one at a time.
- **Refused, with nothing booted:** another lane, an unknown field, `out` not under `build/m2` of the
  clone, any path that resolves outside the clone, a symlink leading out of the clone, a changed
  pinned file, and every request past the grant. The grant is the owner's (`BOOTS GRANTED` /
  `LANE` in the dispatch prompt, `H2_VM_GRANT`); the boots used are the larger of the broker's
  ledger and the real repo's `build/m2/boots.txt`, so a run cannot spend boots the real ledger has
  already counted.
- **What runs outside.** Only the project's runner, pinned (`H2_VM_PIN`: it and `aros-env.sh`
  must be byte-identical to the staged clone), on a private snapshot of the clone the session
  cannot write. Its `make` goes back into the sandbox through a PATH shim
  (`h2dispatch.sh --sandbox-exec`), so the session's Makefile and sources never run unsandboxed.
- **Stopping.** The lane is stopped (`H2_VM_STOP`, default `systemctl --user stop LANE-qemu`)
  after every request, at the wall-clock limit, when the session ends, on SIGTERM/SIGINT and when
  `h2dispatch.sh` disappears.
- **Ledger.** The runner writes its line to the snapshot's ledger; the broker keeps it and reports
  it in `ledger-new.txt` and `status.txt`, and appends it to the real repo's ledger, also for a
  boot cut short by a signal (owner's decision 2026-12-10: the grant is a real budget, and a real
  ledger that falls behind the lane's boot records makes the next hand-run `lane_run.sh` stop with
  "ledger mismatch"). `--vm-no-ledger-mirror` leaves the real ledger only read,
  and `status.txt` then carries a WARNING that the next hand-run boot will stop with "ledger mismatch".

```sh
tools/h2/h2dispatch.sh --repo ~/Work/Kitty --tree TREE --task task.md --out OUT \
    --copy build/m2/boots.txt --copy build/m2/baseline.done --vm l0025 [--vm-no-ledger-mirror] -- ...
```

The two `--copy` files let Kitty's own D41 check (boot records against ledger lines) pass in the
snapshot. Without `--vm` the dispatch is unchanged (one run compared with the `phase-2` script:
identical output but for the random workspace name). Not yet done: a real boot through the broker
(it spends a boot of the owner's grant, now 8 of 8 used, and needs their go-ahead).

## Where it lives

On `phase-2` since merge commit `7985c80` (pushed; the `h2-safe-install` branch is deleted). The wiki record of the merge, `f922a4b`, is pushed too (`7985c80..f922a4b`), and so is its push record (`f922a4b..fbb33d7`). The
merge kept both sides of each conflict: the `TESTS` list holds `test_h2_guard` beside
`test_h2_lib` and `test_h2_report`. On the merged tree all eight `test_h2_*` suites pass under
`ASAN_OPTIONS=detect_leaks=1`, `h2dispatch: 0 failure(s)`, and `h2run guard: 0 failure(s)`.

## Checks

`tests/unit/test_h2_guard.c` (23 checks), `tests/live/h2run_guard.sh` (in `make test-live`; the
old `h2run` fails 5 of its cases), `tests/tools/h2dispatch_test.sh` (in `make test`; a fake
bubblewrap that does not sandbox makes the run stop, and so does a real one with the bus holes
left open, which the previous script ran: `FAIL open user bus (rc=0)`). Run the live guard test
through `tests/live/with-server.sh` (as `make test-live` does); without a server it reports
`h2run guard: 4 failure(s)`. Not verified: the AROS build of `h2run`.

`tests/tools/h2vm_test.sh` (in `make test`, 29 checks): a fake lane with a stub runner, launcher
and stop command, no QEMU. One request boots once and adds one ledger line; past the grant (also
counted from the real ledger) nothing boots; paths outside the clone, a symlink out of it, another
lane, an unknown field and a changed runner are refused; the lane is stopped after the boot, on the
session's exit, on SIGTERM and at the wall-clock limit; the runner's `make` cannot write outside or
reach the user bus; the real ledger gains each boot's line (a boot stopped by SIGTERM included),
and is only read with `--vm-no-ledger-mirror`. `h2dispatch_test.sh`
opens one hole at a time (a writable root, the user bus, the credential store) and each stops the
run, with and without `--vm`, before the broker starts.

## See Also

- [Harness² on AROS](harness2-aros.md)
