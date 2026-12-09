# Dell E6320 deployment record

> Source: project work log, 2026-12-09
> Collected: 2026-12-09
> Published: Unknown

## Deployment status

OpenCode 1.0.0 is installed on the Dell E6320 (machine name "dell5", agent name "e6320") at `SYS:Utilities/OpenCode`. The Dell is on the local network at 192.168.1.81 but no TCP ports are currently open (AROSTCP may not be running).

## Installed components

| Component | Size | Source |
|-----------|------|--------|
| OpenCode | 10701048 | Dell archive (aros-x86_64-dell) from GitHub v1.0.0 |
| OCUpdate | 10176872 | Dell archive from GitHub v1.0.0 |
| ocworker | 10217680 | Dell archive from GitHub v1.0.0 |
| cacert.pem | 182304 | Dell archive from GitHub v1.0.0 |
| OpenCode.guide | 13772 | Dell archive from GitHub v1.0.0 |
| OpenCode.html | 15697 | Dell archive from GitHub v1.0.0 |
| Icons (OpenCode, OCUpdate, OpenCode.guide, drawer, ocworker-autostart) | various | dist/ports/network/opencode/icons/ |
| ocworker-autostart | 2771 | Dell archive from GitHub v1.0.0 |
| Catalogs: german, dutch | 4492, 4420 | Dell archive from GitHub v1.0.0 |

## Update status

- `OCUpdate STATUS`: `installed 1.0.0, target aros-x86_64-dell, channel stable`
- `OCUpdate CHECK` over HTTPS: `OpenCode 1.0.0 is up to date (stable channel)` (rc=5)
- Feed: `https://github.com/Ashahell/Opencode4Aros/releases/download/feed-stable/aros-x86_64-dell.json`

## Machine worker (ocworker)

- Paired as machine "dell5" through LAN forward `http://192.168.1.81:4197`
- Identity: `ENVARC:OpenCode/machine.key`, `.home`, `.url`
- Home: `RAM:`
- Autostart: `S:OpenCode-Run` + `S:OpenCode-Startup` invoked from `S:User-Startup`
- Worker waits for AROSTCP port, then 10s, then runs `ocworker - -`
- Reconnects every 3s when the link drops

## Spike server (host side)

Running on the build host for Dell connections:

- Port: 9292 (agent control), 9192 (bulk transfer)
- Spool: `build/dellvm/spool/` (jobs/, results/, done/)
- Pairs: `build/dellvm/spool/pairs.json` (name: e6320)
- Password: `build/vm/password`
- Started: `python3 build/vm/spike/spike_server.py serve --port 9292 --bulk-port 9192 --spool build/dellvm/spool --pairs build/dellvm/spool/pairs.json`

The Dell's ocworker dials the host's spike server when it comes online. The worker retries every 3s when the link drops.

## What is needed for permanent installation

1. **AROSTCP must be running** on the Dell (`S:ATCP-Startup` starts it in `S:Startup-Sequence`)
2. **The OpenCode app must be started** on the Dell (not yet done as of 2026-12-07)
3. **The ocworker autostart must be verified** - `S:User-Startup` should contain the OpenCode-Startup block
4. **The spike server must be running** when the Dell boots so the worker can connect
5. **The Dell owner must reboot** for the new ocworker (from 1.0.0) to take effect in memory

## What cannot be done from the build host

- Direct filesystem access to the Dell (no open TCP ports, no SSH)
- Building Dell-specific binaries (build/sdk-dell doesn't exist; needs Dell developer dir at `$HOME/Work/lanes/e1000-smp-port-lock-v2/build/bin/pc-x86_64-smp/AROS/Developer`)
- Rebooting the Dell (only the owner can reboot)

## See Also

- [Phase 5 Machine Worker](phase5-worker.md) (ocworker, autostart)
- [Phase 6 Updater and Release Pipeline](phase6-updater.md) (OCUpdate, feeds)
- [Phase 7 Hardening](phase7-hardening.md) (Dell installation, 1.0.0)
- [Packaging a Program for AROS Ports](../aros/ports-packaging.md) (icons, recipe)
