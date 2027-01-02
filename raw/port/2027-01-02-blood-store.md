# Blood: the store is now Blood (bt + bj graph snapshot + glue_store)

`ocore/src/oc_store.c` is empty under `-DOC_BLOOD`; `blood/glue_store.c`
provides the whole `oc_store.h` interface over `blood/bt.blood`, following
the Evq serialized-state pattern: C holds one snapshot byte string, each
call restores it in Blood, operates, and writes the new snapshot back,
size-first, under `ocb_enter`/`ocb_leave` with trap checks.

## The snapshot

`bj.Doc.export` walks the node graph once from the roots and emits a JSON
array of node records (kind, text, keys, kids as table indices), plus a
node-number -> table-index map; `bj.Doc.import` rebuilds one node per
record, so values shared between places (an info in `infos` and in its
Sess, a row in a transcript and in the pending list) stay shared after a
round trip. `bt.Store.snapshot`/`restore` wrap that with the scalars, the
request queue, the change log and the per-session fields. The hot delta
run is dropped on every round trip; it is flushed at the entry of every
mutating call, so dropping it only repeats one duplicate+set.

`bt_*` exports: `bt_new`, `bt_apply`, `bt_complete` (request as JSON),
`bt_take_request` (packed `(state_len<<32)|req_len`, -1 when none), the
`bt_sync_*` family, JSON readers (`bt_sessions`/`bt_session`/`bt_family`/
`bt_messages`/`bt_pending`/`bt_permissions`/`bt_forms`/`bt_projects`/
`bt_catalog`/`bt_shells`), scalar readers, `bt_revision`,
`bt_changes_since`, `bt_req_line`, `bt_req_url`, `bt_catalog_name`.

## Glue lifetime rules (found by the fuzz corpus)

- Readers return fresh `json_loadb` copies held in a cache flushed only
  at the next mutation, matching the C's borrowed pointers. The cache is
  keyed by (export, argument) so the same reader call returns the same
  `json_t`: `json_object_foreach` re-reads its argument on every step,
  and a fresh parse per call crashed `fuzz_store` on a 200-char session
  id. `oc_store_family` stays uncached (a new array per call, as in C).
- This jansson build rejects bare top-level values, so `json_loadb`
  returns NULL for `"null"`; the glue synthesizes `json_null()` for that
  exact text. That was the whole 116-fold-diff: a catalog answered with
  `data: null` must read back as a JSON null, not as absent.
- Request query keys are interned in the glue so a returned request's
  `qk` pointers outlive the parsed JSON, as the C's literals do.

## Verification (2027-01-02)

- `blood test`: 126 pass.
- `make BLOOD=1 blood-storetest`: 26507 steps, 0 differ.
- `make BLOOD=1 test`: pass (including `fuzz-replay`: store 447 inputs).
- `make test`: pass.
- `blood/aros.sh aros-x86_64-dell`: PASS, `aros_lint` 0 ERR on 7 files.
  `glue_store.o` is in the AROS link line; `libocore.a`'s `oc_store.o`
  is never pulled.

Next: wire store-backed `bv` rows/pickers/tab label and `bx.decide`
(ARexx) on top of this store.
