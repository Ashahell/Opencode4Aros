# Harness² safe dispatch: the h2run install guard and a sandboxed h2dispatch

> Source: project work log (this repository), branch `h2-safe-install`
> Collected: 2026-12-10
> Published: 2026-12-10

## Why

The owner wanted Harness² usable on a real repository (Kitty, M2a) without it breaking
anything it should not. Three problems were found.

1. `h2run` wrote every rendered file into WORKSPACE without looking: pointed at a repository it
   replaced the repository's own `AGENTS.md` and left the harness files behind. The old binary,
   run against the new live test, read `FAIL A collision refused (rc=0)` and
   `FAIL A nothing written: AGENTS.md`. The reference never meets this case: its JobBench runner
   (`harness2/benchmarks/jb_opencode_runner.py`, `_stage`) builds every run in a fresh
   workspace under `/tmp/hevo_ws`, overwrites `AGENTS.md` there, copies the task inputs into
   `task_folder`, moves outputs out and deletes the workspace.
2. `h2run` wrote no permission fence; the reference passes `external_directory` in
   `OPENCODE_PERMISSION` (`"*": "deny"` plus the workspace).
3. The fence covers OpenCode's file tools only. In a live run the write tool got
   `Permission denied: external_directory`, then a shell command
   `printf 'escaped\n' > /home/miller/Work/h2-escape.txt` succeeded outside the workspace.

## What changed

- `h2/h2_guard.c` (new): `h2_rel_safe`, `h2_collisions`, `h2_created`, `h2_fence_config`,
  `h2_cleanup_command`. `tests/unit/test_h2_guard.c`: 23 checks, red against a stub first.
- `h2run`: adds an `opencode.json` fence; refuses a WORKSPACE inside a git project but not its
  root; reads every target first (HTTP 404 means absent) and refuses, writing nothing, when a file
  would change existing content or leave the workspace; after the run (also after a timeout or a
  server error) removes exactly the files it created, through a shell in the workspace;
  `keep=1` leaves them. `h2_srv_read_status` reports the HTTP status.
- `tools/h2/h2dispatch.sh` (new): clones the repository at a ref into `$TMPDIR/h2ws.XXXXXX/ws/repo`
  (`--wip` adds uncommitted and untracked files, `--copy` adds ignored paths), rewrites the
  task's repository paths to the copy, starts a private `opencode serve` in a bubblewrap sandbox
  (everything read-only but the run's directory, a private `/tmp`, cleared environment, the
  OpenCode, gh, ssh, gpg and git-credential stores hidden), checks the sandbox first and stops if
  a write outside the run's directory succeeds, runs `h2run`, and returns `changes.patch`
  (against the staged state, so only the run's changes), `status.txt`, the trajectory, logs and
  `--harvest` paths. The repository is only read; the owner applies the patch.
- Tests: `tests/live/h2run_guard.sh` (cases A-E on a throwaway server, in `make test-live`;
  `h2run guard: 0 failure(s)`, and 5 failures with the old binary); `tests/tools/h2dispatch_test.sh`
  (12 checks with a stub h2run and stub server, including a fake bwrap that does not sandbox:
  `a sandbox that does not hold stops the run`; in `make test`).

## Live result

On a throwaway sandboxed server with `model=opencode/big-pickle`, a task against
`/home/miller/Work/Kitty`: the write tool got `Permission denied: external_directory`, the shell
write got `Read-only file system`, `cat ~/.config/opencode/service.json` got
`No such file or directory`, the harness files were removed, and Kitty's HEAD and status were
unchanged.

## Not verified

The AROS build of `h2run` (its source list now includes `h2_guard.c` and `h2_util.c`): this host
has no `build/deps/aros`. `make test` stops early here on a missing upstream fixture
(`link-v1-transcript.json`), unrelated; the Harness² tests were run one by one.
