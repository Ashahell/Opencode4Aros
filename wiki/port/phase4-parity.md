# Phase 4 Desktop Parity

> Sources: project work log, 2026-12-03
> Raw: [Phase 4 log](../../raw/port/2026-12-03-phase4-log.md)
> Updated: 2026-12-03

## Summary

Phase 4 brings the AROS desktop closer to the upstream desktop app. The first slice adds a changes (diff) viewer with revert, a file browser and session search. All pass on QEMU and the Dell; on the Dell a model's edit was shown as a diff and reverted on disk from the AROS desktop.

## Changes and revert

The server gives per-file unified patches (`FileDiff.Info`: file, patch, additions, deletions, status) for a session's last turn (`/api/session/{id}/diff`) or for the git working copy (`/api/vcs/diff?mode=working`). `app/oc_diff.c` turns a patch into rows with old and new line numbers, and pairs deletions with additions for side by side. The Zune class OCDiffView draws them with tinted rows.

Revert is three calls: stage (back to before a user message, files included), clear (undo) and commit (keep). A staged revert shows in the session's `revert.messageID`.

On deep screens the tints are drawn as RGB (`RPTAG_PenMode` off, `RPTAG_FgColor`); on the QEMU screen ObtainBestPen gave grey for every tint.

## Files and search

The Files window lists the work directory (`/api/fs/list`, folders first), opens folders, and shows a file (`/api/fs/read/<path>`) as numbered lines; binary files show a note. Its Find field uses the file-name search. The Search field over the session list filters titles (`search` on `/api/session`). The protocol has a text-match type but no route for it, so there is no search inside files yet.

## Results

| Lane | Result |
|---|---|
| Host | `PASS diff: 24 checks`; `PASS app: 79 checks` |
| QEMU | working-copy diff of this repository: `changes 10 files 284 rows, file 4069 bytes 132 lines, folder 10 entries, search 6 listed 6 titled` |
| Dell | model edit in a scratch project, then `changes 1 files 4 rows, revert staged`; the file was back to "hello world" on disk |

## Still to do in Phase 4

MCP, plugins, providers and credentials, usage, worktrees, a VCS panel; several windows or tabs, notifications, file drop, clipboard; an ARexx port; locale catalogs, keyboard shortcuts, theming; parity deviation notes.

## See Also

- [Phase 3 Desktop](phase3-desktop.md)
- [C Client Design](c-client-design.md)
