# AR02: dropped files travel inline

TypeScript: `packages/app/src/composer/attachments/attachments.ts` sends media the model reads natively inline when it
is at most `MAX_INLINE_BYTES` (20 MiB). Every other file, text included, reaches the model as a path: a local path
when the server is on the same machine, or else a copy staged in the server's `tmp/uploads` through
`experimental.file.write` (`packages/app/src/composer/attachments/destination.ts`).

AROS: a file dropped on the window (AppWindow) is read and sent with the next prompt that names `@name`, as a
`data:` URL in the prompt's `files`, whatever its type. Files over 4 MiB are refused with a notice.

Reason: the AROS machine and the server never share a disk, so a local path means nothing to the server. Staging
goes through an experimental route and leaves copies in the server's temp folder; one inline prompt is simpler and
works for the small files dropped from AROS. The lower cap keeps the base64 copy within the memory of the target
machines.
