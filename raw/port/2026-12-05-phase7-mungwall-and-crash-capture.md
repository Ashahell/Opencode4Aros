# Phase 7 slice 4: Mungwall and crash capture

> Source: project work log (this session)
> Collected: 2026-12-05
> Published: 2026-12-05

## Setup

- Mungwall is switched on by the boot argument `mungwall` (exec `prepareexecbase.c`). A damaged wall raises an `AN_MemoryInsane` alert; `AvailMem(MEMF_CLEAR)` checks every wall. `tests/aros/mwscan.c` calls `AvailMem(MEMF_ANY|MEMF_CLEAR)` and prints `mwscan <label>: scanned, avail N`; the test script ran it after every program.
- The QEMU lane image (riqemu1) does not boot with `mungwall`: `Could not open intuition.library`, then an exception, with VESA and with native graphics. The lane's grub.cfg was put back (compared equal to the saved copy).
- The ISO built from the AROS tree (`build/aros-pc`, Git f4ce436d) boots with `debug=serial mungwall`. Test method: temporary edits in the build tree (grub.cfg first entry, `S/User-Startup` running `Execute SYS:OCTest/run`, an `OCTest` folder with the programs and fixtures), `make -j8 distfiles`, boot the ISO in QEMU with `-nic user,model=e1000,ipv6=off`; output to `DEBUG:` so it lands in the serial log. The edits were reverted and the ISO rebuilt clean.
- AROSTCP could not be started on the ISO (`Run: file is not executable` for a copied AROSTCP), so the network programs ran with no stack.

## Findings

1. First run: `Task : 0x000000004A647900 - ocore network`, `Error: 0x80000003 - Illegal address access`, PC in garbage. oclive returned early when `/api/location` failed without freeing its network task; on AROS a program's code is unloaded at exit, so a task still running executes freed memory (Mungwall fills it).
   - Fix: oclive frees its net task on that path. In ocore, every task started by `oc_task_start` is kept in a list; an `atexit` handler stops them (`oc_task_on_exit`: oc_net registers `oc_net_stop`, oc_ws registers `oc_ws_close`; otherwise join). `tests/aros/tsexit.c` returns from main with a network task running and a request in flight.
2. Run 3: after tsexit, a flood of `[DoPkt] task 'mwscan': BAD handler port ... (action 87) - failing request`. Child processes were created with `NP_Output=Output()`, and the shell's output handle was freed when they ended.
   - Fix: `CreateNewProcTags` no longer passes `NP_Output`/`NP_CloseOutput`; children get their own NIL: streams.
3. Crash capture: AROS writes a crash's details to the serial log only after More... then Log in the requester. `ocore/src/oc_aros_crash.c` installs a trap handler (`tc_TrapCode`) on the main task and every ocore task. It saves the CPU context and sends the task on to a reporting routine lower on the same stack, which writes registers and a frame-pointer backtrace named by `debug.library` (`DecodeLocation`) to the serial log with `RawPutChar`, and to `T:<name>.crash` when the task is not in Forbid/Disable. It then traps again and the saved context goes to the system handler, so the usual requester shows the original crash. Installed in OpenCode, ocworker and OCUpdate. `tests/aros/tcrash.c task|main` crashes on purpose.

## Results

- Mungwall ISO run 2: `PASS rt: 1016 checks`, `PASS golden: 32 checks`, `PASS noise`, `PASS replay: 302 checks`, `PASS store: 8 checks`, `PASS sse: 134 checks`, `PASS big: 15 checks`, `PASS trbig: updates shown 1/1, update 2.0 ms at 2000 turns vs 0.8 ms at 200`, mwscan after each, no wall hit.
- Run 4 (after both fixes): tsexit 5 times with no stack and 3 times with a stack, all `rc=0`, mwscan clean (`mwscan end: scanned, avail 2112373008`). oclive, ocstress and desktop with no stack fail as expected (`no TCP/IP stack is running`) and do not crash.
- `tcrash main` on the ISO: the report on serial named `deep_write+0x4`, `main+0x79`, ... `dos.library CallEntry+0xc9`, then `[UserAlert] Program failed`, `PC   : 0x000000004AAC5AD4`, `Function deep_write (0x000000004AAC5AD0) Offset 0x0000000000000004`.
- `tcrash task` on the QEMU lane: `T:tcrash.crash` held `task "tcrash task", trap 0x00000003`, `tcrash deep_write+0x4`, `tcrash task_entry+0x3d`, `dos.library CallEntry+0x98`, `Kickstart ELF TaskExitStub+0x0`. The lane boots without `debug=serial`, so its serial log stayed empty.
- `ci/aros-test.sh`: `PASS aros-test (qemu): 7/7 programs` and `PASS aros-test (dell): 7/7 programs` (the agent's own line again said `RESULT: FAIL (agent e6320, session 3)`). Gates: `PASS gates: 29 file(s), r12=0, libpthread absent` (aros and aros-dell). Host `make test`: 21 PASS.
