# AR05: provider keys are shown by label only

TypeScript: the provider dialogs (`packages/app/src/providers/connect/`) read stored credentials through the server.

AROS: the Providers page lists integrations from `GET /api/integration` and shows a connected key by its label. The
app stores a key with `POST /api/integration/{id}/connect/key` and removes it with `DELETE /api/credential/{id}`, but
never calls `GET /api/credential`. The key field is a secret field and is wiped after saving.

Reason: `GET /api/credential` returns the key values themselves. Keeping them out of the AROS process means a key
cannot end up in a crash log, the clipboard or an ARexx reply.
