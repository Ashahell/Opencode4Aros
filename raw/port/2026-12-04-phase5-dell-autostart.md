# Phase 5: worker and autostart set up on the Dell

> Source: project work log (this repository): dist/aros/ocworker-autostart
> Collected: 2026-12-04
> Published: 2026-12-04

- The new worker went to `SYS:Utilities/OpenCode/ocworker` (10205584 bytes) and paired as machine "dell5" through the LAN forward `http://192.168.1.81:4197`: `link: welcomed as "dell5" (join)`. `ENVARC:OpenCode` then held `machine.key`, `machine.key.home` and `machine.key.url` beside the existing `client.json`.
- The Dell had no S:User-Startup. Its S:Startup-Sequence runs `S:ATCP-Startup` (lines 160-161), which starts AROSTCP and the spike agent, and then `S:User-Startup` if it exists (lines 164-165).
- The first autostart run wrote S:OpenCode-Run and S:OpenCode-Startup, but `Search S:User-Startup OpenCode` then said "object not found": `>>` does not create a missing file. The script now writes a first line with `>` when S:User-Startup is missing. Run twice, S:User-Startup held one block: `; S:User-Startup`, `If EXISTS S:OpenCode-Startup`, `  Execute S:OpenCode-Startup`, `EndIf`.
- Without a reboot (only the owner reboots the Dell): the hand-started worker was stopped with `Break 14 C`, then `Execute S:User-Startup` ran the boot path. After 25 s T:ocworker.log held `link: welcomed as "dell5" (reconnect)` and the server showed dell5 online. The worker was left running with HOME=RAM:.
- The scratch server and the LAN forward were stopped afterwards; the worker keeps retrying every 3 s until they run again.
