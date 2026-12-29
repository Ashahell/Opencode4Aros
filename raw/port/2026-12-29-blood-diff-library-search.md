# Why the Blood diff module was slow: its own byte loops

> Source: follow-up on spike s16, 2026-12-29
> Collected: 2026-12-29
> Published: 2026-12-29

The first version (2026-12-29-blood-diff-spike.md) was up to 14.58 times slower than the C on Linux.

## Cause

`bd.blood` looked for line ends one byte at a time in Blood, and `glue.c` counted the lines and measured the text the same way in C. The
original C uses `strchr`. Parts of one call on 1000 lines of 4 KB (4099912 bytes), Linux, best of 7, in ms:

| Part | ms |
|---|---|
| The C, whole call | 0.1154 |
| Blood through the glue, whole call | 1.6896 |
| The Blood call alone | 0.8070 |
| The glue's line count, byte loop | 0.7882 |
| Finding line ends with a byte loop in C | 0.9169 |
| The same with `memchr` | 0.0349 |

## Change

`std.bytes.find_byte` in `bd.blood`; `strlen` and `memchr` in `glue.c`. Nothing else.

## Results

`build.sh`: exit 0, every gate passes. `difftest: PASS: 101287 inputs compared, 0 difference(s)` on Linux, on Linux under
`-fsanitize=address,undefined`, and on AROS. The AROS binaries: 0 ERR in `aros_lint`, 0 range-limited relocations.

`bench`, medians in ms per call, one run each. Linux: the build host, with another job running. AROS: ABIv1 79f9976d5b in QEMU
with KVM and 5 GB (2026-12-29-blood-diff-library-search-aros.png). "glue" is Blood as the app would call it; "blood" is the Blood call alone.

| Lines | Shape | Linux C | glue | blood | glue/C | AROS C | glue | blood | glue/C |
|---|---|---|---|---|---|---|---|---|---|
| 1000 | context | 0.0064 | 0.0095 | 0.0040 | 1.48 | 0.0346 | 0.0314 | 0.0109 | 0.91 |
| 1000 | changes | 0.0065 | 0.0096 | 0.0044 | 1.48 | 0.0232 | 0.0228 | 0.0110 | 0.98 |
| 1000 | long | 0.1161 | 0.1560 | 0.0396 | 1.34 | 2.4968 | 1.8958 | 0.0489 | 0.76 |
| 10000 | context | 0.0636 | 0.0969 | 0.0391 | 1.52 | 0.2751 | 0.2423 | 0.0496 | 0.88 |
| 10000 | changes | 0.0649 | 0.0967 | 0.0437 | 1.49 | 0.1590 | 0.1541 | 0.0509 | 0.97 |
| 10000 | long | 5.6357 | 5.6777 | 0.3728 | 1.01 | 24.5211 | 18.9263 | 0.4510 | 0.77 |
| 100000 | context | 1.3467 | 1.8904 | 0.3980 | 1.40 | 2.6236 | 2.4053 | 0.4385 | 0.92 |
| 100000 | changes | 0.6591 | 1.0078 | 0.4434 | 1.53 | 1.5024 | 1.5125 | 0.4552 | 1.01 |
| 100000 | long | 85.3440 | 89.5070 | 8.2986 | 1.05 | 244.8270 | 194.8761 | 8.1743 | 0.80 |

Patches of mostly short changed lines became a little slower on Linux (1000 lines: 1.37 before, 1.48 now). The
Blood call itself did not, so it is the glue; probably `memchr` costs more than the loop on very short lines (not measured).

What is left is mostly the glue: it copies the text and builds the row list twice.

Not run: the Dell, and the module inside the app.
