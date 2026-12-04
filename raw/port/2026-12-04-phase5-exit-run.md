# Phase 5 exit run: a host session edits and builds an AROS C project on AROS

> Source: project work log (this repository)
> Collected: 2026-12-04
> Published: 2026-12-04

## Setup

- Host server: the scratch `opencode serve` on 127.0.0.1:4199 with `OPENCODE_FLAGS=machines` and the nvidia provider; model `nvidia/minimaxai/minimax-m3.1-flash`. QEMU reached it through a socat bridge into the lane's network namespace (guest URL `http://10.0.3.2:4097`); the Dell through a LAN forward (`http://192.168.1.81:4197`), stopped after the run.
- Each machine joined with its own join string (`POST /api/experimental/machine`); the worker ran as `RAM:mw/ocworker URL @RAM:mw/join RAM:mw/id HOME=RAM:mw/home SECS=900` and logged `link: welcomed as "qemu" (join)` / `link: welcomed as "dell" (join)`. Both showed `"type":"online","os":"aros"`.
- The project, `RAM:mw/home/proj` (README, main.c, util.c, util.h), had a planted bug: `sum_to(n)` looped `for (int i = 1; i < n; i++)`, so `sum_to(10)` gave 45, not 55. The native gcc 16.2.0 in `SYS:Developer` built it.
- Driver: `tests/live/machine_drive.py` with a prompt asking the model to read the sources, fix the bug, build with `Developer:bin/gcc -o sumdemo main.c util.c` through the shell tool in the project folder, run `sumdemo`, and reply with its output.

## Results

- QEMU: tools `read:completed read:completed read:completed read:completed read:completed skill:completed edit:completed shell:completed shell:completed`; reply "sum_to(10) = 55"; outcome succeeded. The edit changed `i < n` to `i <= n`; the build shell call `{"command": "Developer:bin/gcc -o sumdemo main.c util.c", "workdir": "qemu:/RAM/mw/home/proj"}` ended with exit 0. Checked on the guest by hand: `util.c` holds `i <= n`, `sumdemo` is 28696 bytes, and running it printed "sum_to(10) = 55".
- Dell: tools `shell:completed read:completed read:completed read:completed read:completed edit:completed read:completed shell:completed shell:completed`; reply "sum_to(10) = 55"; outcome succeeded. The same edit, the build with exit 0, and the run with exit 0. Checked on the Dell by hand: running `sumdemo` printed "sum_to(10) = 55". The worker ended with `PASS worker: machine dell, 1 link(s), 34 file calls, 3 processes, 4 output messages, 0 refused, 45 messages in 45 frames sent`.
- The model's first Dell shell call was `ls -la` (a POSIX habit); it returned exit 0 on AROS.
