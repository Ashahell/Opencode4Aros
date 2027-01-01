# The updater's unpacker in Blood

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

Branch `blood`. `blood/bl.blood` (458 lines) replaces the `-lh5-` decoder of `ocore/src/oc_update.c` and the CRC-16 over its output, under `make BLOOD=1` and `blood/aros.sh`. `blood/glue_lh5.c` keeps the C interface. Archive headers, file names, signature and download stay in C. Written by an OpenCode run (`qwen4-35b-a3b`, about 2 hours), then reviewed and rechecked.

One fault found in review: the glue reserved as many bytes as the archive claims, up to 256 MB, and AROS has no overcommit. It now reserves no more than the file has left. Shown on Linux with 100 MB of address space and a stream that claims 200 MB too much: before, rc -1; after, rc 0.

## Linux

- `make BLOOD=1 blood-lh5test`: 50001 inputs, valid 18685, refused 31316, differed 0. Also 0 under `-O2`.
- Planted faults: without the over-full code check, 2089 differ; with the window starting as zeros, 359 differ. Loosening that check by 9 only was not caught.
- 4259840 decoded bytes, `-O2`, one run: C 40.7 ms, Blood 20.0 ms.
- `make BLOOD=1 test`: 105 PASS lines, exit 0.

## AROS

Both targets build, `aros_lint` 0 ERR. The decoder's two largest stack frames are 4096 and 3256 bytes.

A real update in QEMU, one VM per target: `OCUpdate` with the Blood decoder, built with the version 1.0.3, and the signed 1.0.4 packages (17 files each, all `-lh5-`) from a local stand-in for GitHub.

| Step | `aros-x86_64` | `aros-x86_64-dell` |
|---|---|---|
| CHECK, FETCH, APPLY | rc 0; FETCH took 2 s by `Date` | the same |
| Installed files against the release | 17 identical, 0 differ | 17 identical, 0 differ |
| Updated app: prompt, reply | PASS | PASS |
| ROLLBACK, then the Blood app with all three modules | PASS | PASS |

Not tested: a damaged archive on AROS, the decoder's speed on AROS, an update from inside the Blood app, and the Dell.

Lesson: two full test suites at once disturb each other. `tests/tools/h2vm_test.sh` counts `/tmp/h2vm.*` folders and failed in both.
