# LHA Archives for AROS (-lh0- and -lh5-)

> Sources: project work log, 2026-12-04
> Raw: [Phase 6 slice 1: updater](../../raw/port/2026-12-04-phase6-updater.md); [Phase 6 slice 2](../../raw/port/2026-12-04-phase6-slice2.md); [Phase 6 first release](../../raw/port/2026-12-04-phase6-first-release.md)
> Updated: 2026-12-04

## Overview

The project writes its own LHA archives (level-2 headers) for AROS releases and reads them on AROS without any outside tool. Files can be stored (`-lh0-`) or compressed (`-lh5-`, as LHa for UNIX writes them). bsdtar and 7-Zip read the output too.

## Writer

- `tools/lha/mklha.py OUT.lha [--root DIR] [--lh5] (FILE... | --tree SRC)` keeps every file under DIR/. Nested folders use 0xFF separators, and the UNIX mode goes in extended header 0x50.
- `--lh5` compresses with `tools/lha/lh5enc.c`, which mklha.py builds into `build/host/lh5enc` when needed.
  - The encoder is LZSS with an 8 KB window and matches of 3 to 256 bytes.
  - It finds matches with hash chains and one-step lazy matching.
  - It writes static Huffman blocks of up to 16384 codes, with code lengths up to 16.
- A file that does not get smaller is stored instead.

## Reader

- `oc_lha_unpack()` in `ocore/src/oc_update.c` checks the header and data CRCs.
- It refuses names with "..", ":" or "\\", and files outside the root. On the host it applies the UNIX mode.
- The `-lh5-` decoder follows LHa for UNIX's read_pt_len, read_c_len, decode_c and decode_p. It reads canonical codes a bit at a time and uses an 8 KB ring.
- Corrupted compressed data stops with a CRC error or "bad compressed data", not a crash.

## Sizes and speed

| What | Stored | -lh5- |
|---|---|---|
| App folder (`build/aros/app`, 31235480 bytes) | — | 8386356 bytes, packed in 2.2 s |
| Release archive, QEMU build | 31229854 | 8391565 |
| Release archive, Dell build | 31232310 | 8392229 |

- QEMU lane: FETCH (download plus unpack) of the -lh5- archive took 26752 ms.
- Dell: FETCH took 3730 ms; from GitHub over HTTPS it took 4597 ms. With the stored archive, FETCH took 1603 ms.

## Tests

- `tests/fixtures/update/lh5.lha` comes from `tests/tools/mk_lh5_fixture.py`: words, same, noise, tiny and empty. `test_update` builds the same bytes and compares; it passes on the host, QEMU and the Dell.
- `tests/tools/test_mklha.py` uses bsdtar to read `--lh5` output back.

## See Also

- [Phase 6 Updater and Release Pipeline](../port/phase6-updater.md)
- [AROS contrib components](aros-contrib-components.md)
