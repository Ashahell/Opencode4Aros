# Ideas borrowed from ocb, 2027-01-02

Checked each candidate idea against this tree before
changing anything:

- **Crash-safe local persistence** — already present.
  `oc_local_save` writes `client.json.new` and renames
  (DeleteFile + Rename on AROS), so a crash leaves the
  old file or a stale `.new`. Borrowed the *test* idea
  instead: new standalone `tests/unit/test_local.c`
  (in `make test`, no server needed) proves a truncated
  main file with a stale `.new` loads as a fresh
  document, and that a save after the crash survives a
  reload. No append-only JSONL rewrite: the atomic
  whole-file write already gives the same guarantee
  for this small document.
- **Undo safety** — server-owned. Revert is
  `POST /api/session/{id}/revert/stage`, then an
  explicit commit (Keep) or unrevert; the server owns
  the files. The client's explicit commit is the gate.
  ocb's local "only revert files still as the last step
  left them" rule does not map; nothing changed.
- **Prompt history after restart** — already present:
  `oc_view_history_push` keeps the last 50 prompts,
  newest last, no equal neighbours, in `client.json`,
  saved on send. `@` currently finds files only;
  `@`-lines/agents/skills need server-side prompt
  semantics and were not taken.
- **Crash-in-the-middle tests** — borrowed as
  `test_local` above (host-only). ocb's long-chat and
  crash-in-the-middle `bench/` runs target an embedded
  engine; our equivalent durability surface is the
  local document, now covered.

Verified: `build/host/test_local` PASS (12 checks),
`make test` passes. Not run: `make BLOOD=1 test`,
`blood/aros.sh` (host-only test change).
