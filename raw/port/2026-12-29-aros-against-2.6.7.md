# The app on AROS against OpenCode 2.6.7

> Source: project work log, 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

Set-up: AROS ABIv1, upstream 79f9976d5b (ISO built 2026-12-10) in QEMU with KVM, rtl8139, AROSTCP started by the ISO's own
Package-Startup; programs from `make aros` with `build/sdk-dell`; throwaway `opencode serve` 2.6.7 on the host's loopback.
Prompts went to OpenCode's free models.

## First run, at 5eef47c

- App window (`SECS=75 PROMPT STATUS TABS`): `PASS desktop`, prompt and reply shown, status 9 parts, tabs stage 6, "server 2.6.7 too new".
- `tests/live/test_app.c`, on AROS for the first time: 128 of 129 checks. Its files and git repository were made on the
  server's side beforehand, because the test expects client and server to share a disk.
- `ocrexx`: GETSTATUS, NEWSESSION, PROMPT, LASTREPLY (`PING`), QUIT rc 0; unknown command rc 10.
- `oclive` 60 s with `drive.py`: 10 checks, 0 failed, ws 11/11.
- `ocworker`: joined; a model read a file, ran `Version` and wrote a file. Paths for the model are `/RAM/home`, not `RAM:home`.

## The failed check: an attachment missing from the app's copy of the message

- `session.inbox.enqueued` carries the prompt with its files; `session.inbox.delivered` came 4 ms later.
- `inbox_row` in `ocore/src/oc_store.c` made the transcript message from the text only. The files were on the queued item,
  which delivery removes, so they were gone until the messages were read again. The server always had the file.
- Not AROS only: with the session left to settle before the prompt, the test failed 3 of 3 times on Linux.
- Not visible in the app: the transcript does not show a user message's files.
- Upstream's store (`cli-rs/crates/store/src/inbox.rs`) copies text, files, agents, skills and metadata. Ours now copies
  files too; agents, skills and metadata are still left out.
- New test `queued_files` in `tests/unit/test_store.c` fails without the fix. The store oracle has no queued item with files.

## After the fix, with OC_HOST_MAX 2.7.0

- Linux: `make test` rc 0; the settled live test 3 of 3 passes, the normal one 131 checks, 0 failures.
- AROS: `test_app` 129 checks, 0 failures, both normal and settled; `PASS desktop` twice with `DROP=`: "drop hello.txt 25 bytes,
  sent inline, server 2.6.7 in range".

## Also seen

- AROS's cdrom-handler crashed once (0x80000003 in Find_Dev_List) while programs ran from the CD. With the programs on a FAT
  disk and `C:` copied to RAM it did not happen again. Cause not looked into.
- `test_app` run again on the same server fails "nothing listed there yet": sessions of the earlier run are still there.
- `test_app` ends with "unfreed signal 0x10000" (curl's socket base; the test does not call `oc_aros_tls_task_exit()`).

Not tested: the Dell, the `aros-x86_64` target (no SDK), OpenCode 2.7.0.
