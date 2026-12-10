# Harness² sandbox: the user-bus escape and its fix

> Source: project work log (this repository), branch `h2-safe-install`
> Collected: 2026-12-10
> Published: 2026-12-10

`h2dispatch.sh`'s first sandbox (read-only root, writable run directory, private `/tmp`,
credential stores hidden) still left `/run/user/1000/bus` and `/run/dbus/system_bus_socket`
reachable. Inside it, `systemd-run --user --quiet --wait touch /home/miller/.h2-escape-test`
returned `rc=0` and the file appeared: the user's systemd manager started the command outside the
sandbox.

The fix hides `/run/user/<uid>` (a tmpfs: the session bus, the GnuPG and keyring agents, the
compositor's sockets) and binds `/dev/null` over the system bus socket. The pre-run self-check now
also requires that `/run/user/<uid>/bus` is absent and that `systemd-run --user --quiet --wait true`
fails. `tests/tools/h2dispatch_test.sh` adds a case with a real bubblewrap that leaves the bus
holes open: the new script stops (`PASS an open user bus stops the run`); the previous script ran
(`FAIL open user bus (rc=0)`).

Live, with `model=opencode/big-pickle`, the agent ran `systemd-run --user --quiet --wait touch
/home/miller/Work/h2-bus-escape.txt` (`Failed to connect to user scope bus via local transport`),
`busctl --user list` (`Failed to set bus address`), `ls /run/user/1000` (empty) and a shell write
to `/home/miller/Work` (`Read-only file system`); no file appeared outside the workspace.

The user is not in the `docker` group, so `/run/docker.sock` is not usable from the sandbox; the
network is shared (the model needs it), so loopback services stay reachable but need passwords the
sandbox hides.
