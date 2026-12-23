# The Dell paired with a permanent server, and output lost on its FAT disk

> Source: setup and runs on the build host and the Dell, 2026-12-23
> Collected: 2026-12-23
> Published: 2026-12-23

## Setup

- Server: user unit `opencode-dell.service` on the build host, OpenCode 2.6.7 with `OPENCODE_FLAGS=machines`,
  port 4197 on the LAN address, starts at boot (linger is on). Its config, sessions and pairings live in
  ~/.local/share/opencode-dell, apart from the normal service. The password is in ~/.config/opencode-dell/env
  (mode 600). Without it every route tried answers 401.
- The Dell is machine "dell". Pairing kept in ENVARC:OpenCode/machine.key*; autostart serves
  SYS:OpenCodeHome (was RAM:). Online 44 s after a reboot, 3 s after a server restart.
- `ocworker-autostart` cannot rewrite S:OpenCode-Run while the script is still held open: it exits with 20.
  After a reboot, with the worker stopped by Break, it ran.

## Output lost on FAT

`Type hello.txt` through the model gave "(no output, exit code 0)", while the output file held 20 bytes.
The worker had opened the file while it was empty and kept that handle; on the Dell's FAT disk it never
showed what the shell wrote later, so the exit reported 0 bytes. On RAM: it does. The runs recorded in
2026-12-23-worker-output-file.md missed it: a command that writes before the worker's first look is
counted right.

Fix: the worker opens the home's output file only after the shell has closed it. New check in test_mproc
("late output counted"): with the old code it fails on the Dell's disk (0 bytes) and passes on RAM:; with
the fix it passes on both, and on the host (30 checks; AROS 24).

Through the permanent pairing afterwards: `Type hello.txt`, a script that prints after `Wait 1`, `Version`,
and a background `Wait 60` with a 4 s timeout, gone when looked for afterwards.

Installed: ocworker 10222504 bytes, sha256 b384030613f8..., read back identical after the reboot.
