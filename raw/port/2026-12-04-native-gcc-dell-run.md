# Native gcc 16.2.0: final run on the real Dell

> Source: project work log (this repository), spool /tmp/spike_spool_laptop
> Collected: 2026-12-04
> Published: 2026-12-04

After the owner rebooted the Dell, which cleared the processes the vfork builds had left hung, the final build was installed with `RAM:ocfetch -x 192.168.1.81 8099 /stage-sdk-dell.tar SYS:` (119562240 bytes).

- `Developer:bin/gcc -o RAM:hn RAM:hn.c`: rc=0 in 10007 ms; `RAM:hn` printed "built on AROS by gcc 16.2.0".
- `Developer:bin/gcc -c -o RAM:m2.o RAM:m2.c`: rc=0 in 4348 ms. `Developer:bin/gcc -O2 -o RAM:m RAM:m1.c RAM:m2.o`: rc=0 in 5894 ms; `RAM:m` printed "2+3=5".
- `Developer:bin/gcc -c -o RAM:bad.o RAM:bad.c` reported `error: 'x' undeclared` on stderr.
- `Status` afterwards showed no gcc, collect-aros or `vfork()` processes left behind.
