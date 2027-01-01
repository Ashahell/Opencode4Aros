# The Blood build of the app on the Dell

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

Branch `blood` at `75d510f`, target `aros-x86_64-dell`, started once from a script in `RAM:bl` with `Stack 1048576`. The same script passed in QEMU first. Server: a throwaway OpenCode 2.7.0 on the host, with a test project holding one changed file. The Dell had a new system that day (`Version FULL`: Kickstart 51.51, 12/31/26), including a newer Shell. The installed 1.0.4 stayed in place and its worker kept running.

| Step | Result |
|---|---|
| App: connect, prompt, reply | PASS, "server 2.7.0 in range" |
| App again with `DIFF=workingsides FILE=notes.c` | PASS, changes 1 file 29 rows, file 295 lines, as in QEMU |
| `locktest` | 184862 diffs, 1403 streams, 0 wrong, highest inside 1, PASS |

- All 6 log lines reached the USB stick (`SYS:oc267/blood.txt`) and the host.
- The app's settings file was put back and compared equal.
- `locktest-nolock` was left out: it can crash the machine.
- Afterwards `RAM:bl` could not be deleted ("object is in use"). Cause: [the notification server](2027-01-01-stuck-folder-notification-server.md), not Blood.

## Not tested

Speed inside the app, and a run of an hour or more.
