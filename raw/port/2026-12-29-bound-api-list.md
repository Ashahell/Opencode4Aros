# The list of operations and events the client uses, made complete and checked

> Source: project work log, task "bound-list", 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

`tools/apidiff/bound.txt` tells `apidiff.py` which upstream changes matter to the client. It was kept by hand and had
28 entries, so "0 bound" proved little. It now has 134 entries (60 operations, 74 events), and `make test` fails when
the client uses something that is not on it.

## Who did what

`nvidia/qwen/qwen4-35b-a3b` in OpenCode, sandboxed, wrote the list, `tools/apidiff/boundcheck.py` and 7 tests. It hit its
limit of 9000 seconds before its recording of real requests passed and before any notes. Claude reviewed it, closed the
hole below, added 2 tests, made the recording and wrote this record.

## The check

`boundcheck.py` reads every string literal of 25 client files (2729 literals, 60 of them paths, 80 event types) and
compares them with the generated operation table (205 operations) and event tags (106 event types).

- **Hole in the first version:** a path passed when one of its operations was listed. Each entry was removed in turn:
  20 of 134 removals went unnoticed, among them `session.create` and `session.interrupt`.
- **Now:** every operation a path can lead to must be listed, or be in `NOT_USED` with a reason. Tails of
  `/api/session/<id>` are checked too. The same test: 133 of 134 removals are reported. The other is `server.pair`,
  which only the live test uses.
- **Limit:** a literal does not say which method is sent. If the client starts to use one of the 7 operations in
  `NOT_USED`, the check does not notice. Remove the entry there when that happens.

Entries removed from the old list because the client has no code for them: `pty.*` (operations and events),
`event:session.status`, `session.remove`, `experimental.machine.add`.

## Real requests

`test_app` ran twice against a throwaway OpenCode 2.6.7 server through a pump that forwards bytes unchanged and saves
them: 131 checks, 0 failures, both times. It sent 127 and 129 requests, to 48 different listed operations. The only request outside
the list was `session.form.create`, 2 per run, which the test itself sends to have a form to answer.

The model's own recording proxy, which parsed the requests, made the attached-file check fail in 3 of 3 runs. The
byte pump did not, so the client is not at fault. Why that proxy failed was not established. One of the model's 3 direct runs
failed another check (`test_app.c:268`, the agent switch), so the live test can fail now and then.

## v2.4.5 to v2.6.7 with the complete list

106 additive, 10 breaking, 1 bound (it was 0 bound with the old list).

- `Model.Type`: harmless. The new version adds `"speech"` to the named values, and the schema accepts any string in both
  versions. No client code reads the field.

`apidiff.py` counts any changed union alternative as breaking and exits with 1, so `ci/upstream.sh` now stops at this change.
That is a false alarm of `apidiff.py`, not fixed here.

## Not done

- The app on AROS against a 2.6.7 server. `OC_HOST_MAX` stays "2.5.0" until then.
- v2.7.0 was not compared.
