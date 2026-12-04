# AR08: the AROS machine worker serves files, not processes yet

TypeScript: the home (`packages/core/src/machine/driver.ts`) sends a worker every `ToWorker` message in
`packages/core/src/machine/wire.ts`: file calls, processes (`start`, `stdin`, `attach`, `kill`, `release`) and peer
links, and expects each answered. The worker program is not in this monorepo; the test fixture
`packages/core/test/fixture/machine-worker.ts` stands in for it. A hello names Node's OS (`linux`, `darwin`, `win32`).

AROS: `ocworker` answers the file calls with the semantics of `packages/core/src/environment/local.ts` (stat does
not follow a final symlink, write makes parents, remove is recursive and quiet, mkdir makes parents, move into a
folder keeps the name). It refuses `start`, `attach` and `kill` with a `failed` reply, `stdin` with `ok: false`, and
every peer request with `ok: false`. Its hello says `os: "aros"`. Paths map between POSIX and AROS: `/VOL/a/b` is
`VOL:a/b`; `/` alone has no AROS name and fails. Besides answering the home's pings, the worker pings the home after
20 seconds without a message.

Reason: processes need `SystemTags` and pipes and come in the next slice; peer links run over Iroh, which has no AROS
port. AROS has no single root, so the volume becomes the first path part. The home drops a link it has not heard
from for a whole 30-second ping interval; on AROS the link dropped that way until the worker answered pings itself.
