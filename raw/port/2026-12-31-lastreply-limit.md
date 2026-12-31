# The LASTREPLY limit

> Source: project work log, 2026-12-31
> Collected: 2026-12-31
> Published: 2026-12-31

An ARexx script that asked the app for the last reply got only its beginning when the reply was long, with no sign that the rest was missing. Seen on AROS on 2026-12-30 with a reply full of umlauts: 3796 bytes came back. Fixed 2026-12-31: LASTREPLY returns the whole reply, up to what one ARexx string can hold (65535 bytes after the codeset conversion), and fails with 10 above that; COPY REPLY still copies the whole reply whatever its length.

## The cut

- `rexx_call()` in `app/aros/opencode.c` had `char res[4096]` (line 1494 before the change), and `oc_rexx_run(..., char *res, size_t n)` in `app/oc_rexx.c` copied into it with `snprintf`: every command's result was cut at 4095 bytes.
- The text is UTF-8 there and is converted to the system's character set afterwards, so umlauts shrink: that is why 3796 bytes arrived.
- Zune on upstream AROS master 3d94be4a78, `workbench/libs/muimaster/classes/application.c`: `MUIA_Application_RexxString` is copied with `StrDup` (line 2121) and handed to the script with `CreateArgstring(text, strlen(text))` (line 3145). No 4 KB limit there.
- `CreateArgstring` (`workbench/libs/rexxsyslib/createargstring.c`, same revision) documents lengths from 0 through 65535 and does not check: `ra_Length` is a `UWORD` (`compiler/include/rexx/storage.h:97`). A longer text gives the script a wrong length. So 65535 bytes, counted AFTER the conversion to the system's character set, is the most one result can hold.
- `COPY REPLY` puts the whole reply on the clipboard, whatever its length.

## The change

- `oc_rexx_run()` now fills an `oc_buf` (the caller's buffer, freed by the caller); no fixed result buffer remains, and none was put in its place. GETSTATUS builds its line with `oc_buf_put`, LASTREPLY fills the buffer through `oc_view_last_reply`. Every path frees what it allocates; the early returns happen before the buffer exists. Out of memory: the code checks every allocation it makes (`cs_to_local()`'s NULL now fails the command with 10); `oc_buf`'s own grow aborts on failure, the shared ocore behaviour, unchanged.
- The 65535-byte limit is applied in one place, on the converted text, and only there: `rexx_call()` asks `oc_rexx_fits()` - a small function in `app/oc_rexx.c`, testable on Linux - after `cs_to_local()`. A result that does not fit fails the command with the existing code 10 and an empty RESULT: the smallest behaviour a script can notice, a return code. Silently returning a shortened text was the fault being fixed, so it is not done. A note in RESULT was not chosen: it would need a message-catalog entry, and this change must not touch the catalogs.
- No new ARexx command, template or option: the too-long case uses an existing return code (10), distinct from LASTREPLY's other failure (5, no session). COPY REPLY already copies the whole reply.
- `app/oc_rexx.h` and the ARexx chapter of `docs/OpenCode.md` say what LASTREPLY returns, the limit and COPY REPLY; the guide's table now also lists COPY (REPLY/S) and QUIT, as the code has them. The generated guide (`build/aros/app/OpenCode.guide`) carries the same text.

## Tests (tests/live/test_app.c)

- LASTREPLY returns every byte of a reply of exactly 4095, 4096, 4097 and 60000 bytes. The text is built full of two-byte umlauts, with one across byte 4095, where the old cut landed. The reply lives in a synthetic session put into the store with `oc_store_apply()` (`session.step.started`, `session.text.started`, `session.text.ended`, the server's own shapes), so the check does not depend on what the server answered; the test's tab is closed again and the selection goes back.
- The limit function `oc_rexx_fits()` at 0, 65534, 65535, 65536, 200000 and (size_t)-1.
- LASTREPLY with no session returns 5; with a session whose run left no reply it returns 0 and an empty result.
- 16 checks added (1 no-session, 6 limit function, 8 length, 1 no-reply); the run reports 147.

## Pages relied on

- This project's wiki, searched for ARexx and LASTREPLY: `wiki/index.md`, `wiki/port/phase4-parity.md` (the ARexx port and its QEMU/Dell results), `wiki/port/architecture-final.md` (the port lists the eight commands), `wiki/port/blood-on-aros.md` (the LASTREPLY lesson: 3796 bytes, result buffer 4096).
- Vulkan4AROS, read-only: `bash ~/Work/projects/Vulkan4Aros/scripts/agent_lookup.sh rexx argstring zune` returned only autodocs stubs (rexxsupport, locale, rexxsyslib); nothing that fits.
- Upstream AROS, read-only checkout `~/Work/aros-up/AROS` at `origin/master`: `compiler/include/rexx/storage.h`, `workbench/libs/rexxsyslib/createargstring.c`, `workbench/libs/muimaster/classes/application.c` (lines above).

## Gates (output lines copied)

- G1, the new tests fail with the old cut put back in a scratch copy (the cut restored in the scratch `oc_rexx.c`: `snprintf` into a fixed 4096-byte buffer; same tests against the throwaway server):

  ```
  FAIL tests/live/test_app.c:256: LASTREPLY gives all 4096 bytes (got 4095, rc 0)
  FAIL tests/live/test_app.c:256: LASTREPLY gives all 4097 bytes (got 4095, rc 0)
  FAIL tests/live/test_app.c:256: LASTREPLY gives all 60000 bytes (got 4095, rc 0)
  FAIL app: 147 checks, 3 failure(s)
  ```

  The 4095-byte case passes there, as it fits the old cut: the tests catch the cut itself.
- G2: `PASS app: 147 checks, 0 failure(s)` (`ASAN_OPTIONS=detect_leaks=1 tests/live/with-server.sh build/host/test_app @BASE pw`); `PASS view: 135 checks, 0 failure(s)` (`ASAN_OPTIONS=detect_leaks=1 build/host/test_view`).
- G3: `make -j4 aros` ends with exit 0, the stack check included: `PASS gates: 33 file(s), r12=0, libpthread absent`; every stack summary ends `0 ERR, 1 WARN`, the WARN being the pre-existing `[WARN] STACK-RECURSION remove_all: counted once each`, identical in binaries the change does not touch (OCUpdate, ocworker). Re-run after the guide change, same result.
- G4: `python3 -I ~/.agents/skills/aros-architecture/aros_lint.py build/aros/app/OpenCode`: `[SUMMARY] 1 file(s) checked: 0 ERR, 0 WARN, 7 OK`.
- G5: `python3 -I ~/.agents/skills/aros-architecture/archguard.py --src app`: `[SUMMARY] 21 source file(s): 0 ERROR, 0 DISCUSS (not discussed), 0 WARN`.
- G6: `grep -n '4096' app/oc_rexx.c app/aros/opencode.c` after the change leaves two lines, neither cuts a command's result: `opencode.c:1391`, a fixed-width sample string ("http://a-long-server-name.example.net:4096 and room to spare") that keeps the connect window wide enough to read a whole address; `opencode.c:1890`, `MUIA_String_MaxLen, 4096`, the prompt field's input limit. `app/oc_rexx.c` has none.
- G7: `python3 -I ~/.claude/skills/karpathy-llm-wiki/scripts/check_evidence.py . wiki/port/phase4-parity.md wiki/port/blood-on-aros.md`: `0 fidelity suspect(s), 0 evidence error(s), 0 unreferenced raw file(s)`.

## Review, and the run on AROS

Written by an OpenCode run (Qwen4 35B-A3B); G1 to G5 were run again in review. One change was made there: when `cs_to_local()` returns
NULL (no memory), the command fails with 10. Before, it returned 0 with an empty RESULT, which looks like an empty reply. This path was not
tested.

QEMU, OpenCode server 2.6.7, a scripted model whose replies have an exact length and many umlauts, `tests/aros/ocrexx.c` as the script. The
same results on aros-x86_64 and aros-x86_64-dell:

| Reply, bytes after conversion | LASTREPLY | COPY REPLY |
|---|---|---|
| 100 | 0, every byte equal | 100 bytes, read back 100 |
| 4097 | 0, every byte equal | 4097 bytes, read back 4097 |
| 65535 | 0, every byte equal | 65535 bytes, read back 65535 |
| 65536 | 10, empty result | 65536 bytes, read back 65536 |

The 100-byte reply was asked for after the failed one, so the port goes on working. The app ended with PASS; no crash lines in the serial logs.

## Not done

- The Dell, and a script in a real Rexx interpreter. Both were done later the same day: [LASTREPLY on the Dell and from real ARexx scripts](2026-12-31-lastreply-dell-and-arexx.md).
