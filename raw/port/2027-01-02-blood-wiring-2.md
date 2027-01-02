# Blood wiring pass 2 (2027-01-02, branch `blood`)

Wired the remaining pure halves, in order of C removed and what they unblock:

- `bp` (blood/bp.blood + blood/glue_mproc.c): `signame`, `exit_code` and
  `output_at` (packed run list). C keeps the process struct and buffers.
- `bu` (blood/bu.blood + blood/glue_update.c): `parse` (field extraction;
  jansson kept only as a syntax probe so the "not a JSON object (%s)"
  error is unchanged, and `size` now requires a digit-only integer text
  like `json_is_integer`), `message` (layout over bytes; SHA-512 stays
  in C), `cafile`, `safe_rel`, `crc16`, `le16`, `le32`, `join_path`.
- `br.call_error` (blood/br.blood + new blood/glue_rt.c): `oc_call`'s
  non-2xx decision over the dumped body; the C keeps the string
  pointers into its `json_t`. Makefile gained glue_rt and BLOOD_TEST
  links for test_rt/test_golden/test_replay and the event/decode
  fuzz replays; blood/aros.sh builds a -DOC_BLOOD oc_rt.o.
- `by` bodies (blood/by.blood + blood/glue_app.c): `create_body`,
  `prompt_body` (picked names packed, attached nodes as JSON text),
  `revert_body`, `permit_body`, `agent_body`, `last_turn`. JSON-in /
  JSON-out, size-first.
- `be` Evq (blood/be.blood + blood/glue_sse.c): the batch queue is
  serialized JSON state held by the C (`oc_evq.blood_state`); each op
  parses, operates and writes back, with six i64 stats cached in the
  struct so `merged`/`overflow`/`n` and `oc_evq_has_cur()` keep
  working. `oc_net.c` now asks `oc_evq_has_cur()` instead of reading
  `evq.cur`.

Also: Makefile `BLOOD_SRC` now lists every blood/*.blood module
(it was missing most of them, so edits did not always rebuild the
library); `package.blood` admits `br_*`.

Verification (all on this pass, 2027-01-02):
- `blood test`: 123 passed.
- `make BLOOD=1 test`: pass. `make test`: pass.
- `blood/aros.sh aros-x86_64-dell`: PASS, aros_lint 0 ERR.
- Nothing run on the Dell hardware in this pass.

Still stateful and unwired: `bt.Store` (snapshot FFI next), store-backed
`bv` rows/pickers/tab label, `bx.decide` (ARexx). Still entirely C:
app/aros GUI, oc_net transport, oc_ws socket, oc_mproc process
control, oc_mfs file calls, worker, h2 harness, app main loop.
