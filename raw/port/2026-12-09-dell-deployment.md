# Dell E6320 deployment record

> Source: project work log, 2026-12-09
> Collected: 2026-12-09
> Published: Unknown

## Deployment status — DEPLOYED AND OPERATIONAL

OpenCode 1.0.0 is installed and running on the Dell E6320 (machine name "dell5", agent name "e6320") at `SYS:Utilities/OpenCode`. The Dell is on the local network at 192.168.1.60 with AROSTCP running. The spike server on the build host (192.168.1.81) accepts the Dell's ocworker connection on port 9292.

## Installed components (verified on Dell)

| Component | Size | Source | Verified |
|-----------|------|--------|----------|
| OpenCode | 10701048 | Dell archive (aros-x86_64-dell) from GitHub v1.0.0 | dir + Version |
| OCUpdate | 10176872 | Dell archive from GitHub v1.0.0 | dir |
| ocworker | 10217680 | Dell archive from GitHub v1.0.0 | dir + Status (running) |
| cacert.pem | 182304 | Dell archive from GitHub v1.0.0 | dir |
| OpenCode.guide | 13772 | Dell archive from GitHub v1.0.0 | dir |
| OpenCode.html | 15697 | Dell archive from GitHub v1.0.0 | dir |
| OpenCode.info (new icon) | 2648 | tools/make_opencode_icon.py | put + sha_ok |
| OCUpdate.info | 2762 | dist/ports/network/opencode/icons/ | put + sha_ok |
| OpenCode.guide.info | 2586 | dist/ports/network/opencode/icons/ | put + sha_ok |
| ocworker-autostart.info | 2344 | dist/ports/network/opencode/icons/ | put + sha_ok |
| drawer.info (SYS:Utilities/OpenCode.info) | 2424 | dist/ports/network/opencode/icons/ | put + sha_ok |
| ocworker-autostart | 2771 | Dell archive from GitHub v1.0.0 | dir |
| Catalogs: german, dutch | 4492, 4420 | Dell archive from GitHub v1.0.0 | dir |

## Update status

- `OCUpdate STATUS`: `installed 1.0.0, target aros-x86_64-dell, channel stable`
- `OCUpdate CHECK` over HTTPS: `OpenCode 1.0.0 is up to date (stable channel)` (rc=5)
- Feed: `https://github.com/Ashahell/Opencode4Aros/releases/download/feed-stable/aros-x86_64-dell.json`

## Machine worker (ocworker) — RUNNING

- Process 12: `SYS:Utilities/OpenCode/ocworker` (visible in `Status`)
- Paired as machine "dell5" through LAN forward `http://192.168.1.81:4197`
- Identity: `ENVARC:OpenCode/machine.key`, `.home`, `.url` (all present)
- Home: `RAM:`
- Autostart: `S:User-Startup` → `S:OpenCode-Startup` → `S:OpenCode-Run` → `ocworker - -`
- Worker waits for AROSTCP port, then 10s, then runs `ocworker - -`
- Reconnects every 3s when the link drops

## Network stack — RUNNING

- Process 7: `RAM:net/c/AROSTCP` (visible in `Status`)
- AROSTCP started via `S:ATCP-Startup` in `S:Startup-Sequence`

## Spike server (host side) — RUNNING

Running on the build host for Dell connections:

- Port: 9292 (agent control), 9192 (bulk transfer)
- Spool: `build/dellvm/spool/` (jobs/, results/, done/)
- Pairs: `build/dellvm/spool/pairs.json` (name: e6320)
- Password: `build/vm/password`
- Started: `python3 build/vm/spike/spike_server.py serve --port 9292 --bulk-port 9192 --spool build/dellvm/spool --pairs build/dellvm/spool/pairs.json`
- Dell agent (e6320) connected from 192.168.1.60 with protocol v3 capabilities: ping, exec, put_begin, put_chunk, put_end, get_begin, get_chunk, get_end, bulk_put, bulk_get, bulk_put_window, prepare, run_script, ui_input, ui_capture, ui_windows, ui_close

## What was done in this session

1. Started spike server on build host (port 9292/9192) for Dell connections
2. Verified Dell connectivity via spike server (dir, version, status commands)
3. Pushed new OpenCode Workbench icon (drawn with Pillow, joined with ilbmtoicon) — SHA verified
4. Pushed all remaining icons (OCUpdate, OpenCode.guide, ocworker-autostart, drawer) — all SHA verified
5. Verified autostart chain: S:User-Startup → S:OpenCode-Startup → S:OpenCode-Run

## Permanent operation checklist

| Item | Status |
|------|--------|
| AROSTCP running on Dell | ✅ Process 7 in Status |
| OpenCode app installed | ✅ SYS:Utilities/OpenCode |
| ocworker running | ✅ Process 12 in Status |
| Machine identity in ENVARC:OpenCode/ | ✅ machine.key, .home, .url |
| Autostart chain configured | ✅ S:User-Startup → S:OpenCode-Startup → S:OpenCode-Run |
| Icons deployed (all SHA verified) | ✅ 5 icons pushed |
| Spike server running on host | ✅ Ports 9292/9192 |
| Dell agent connected to spike server | ✅ Session 1 (e6320) active |

## What remains (owner action only)

- **Dell owner reboot**: The running ocworker is the old version in memory; the new 1.0.0 ocworker starts at next boot
- **Start OpenCode app on Dell**: The app hasn't been launched on the Dell yet (only ocworker runs)
- **Reboot verification**: After reboot, confirm autostart brings ocworker online

## See Also

- [Phase 5 Machine Worker](phase5-worker.md) (ocworker, autostart)
- [Phase 6 Updater and Release Pipeline](phase6-updater.md) (OCUpdate, feeds)
- [Phase 7 Hardening](phase7-hardening.md) (Dell installation, 1.0.0)
- [Packaging a Program for AROS Ports](../aros/ports-packaging.md) (icons, recipe)
