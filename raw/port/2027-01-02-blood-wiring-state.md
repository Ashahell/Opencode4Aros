# Blood wiring state after the 2027-01-02 wiring pass

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

On branch `blood`, the wiring pass of 2027-01-02 put the
JSON-subtree and document operations into the `BLOOD=1` build:
the `oc_view` JSON-subtree helpers, the transcript builder,
`oc_view_history_push`, `oc_view_anchor_at`, OCUpdate's argument
parsing, `oc_local`'s document operations, `oc_form`'s rules and
`oc_event_merge`. Each follows the glue pattern: a Blood export
over byte cores, size-first, a `glue_*.c` presenting the C
signature with a trap check under `ocb_lock`, and an
`#ifndef OC_BLOOD` guard on the C function.

Findings:

- This system's jansson returns NULL from `json_dumps` for a bare
  string and from `json_loadb` for a bare scalar, so the glue
  escapes bare strings itself and loads `oc_form_parse`'s scalar
  result through a `[value]` wrapper.
- `bf_check` encodes a failing check as `-len` with the error
  text in the output buffer; 0 means the answer passes.
- `be_merge` returns the merged JSON length on a sizing call and
  1 on the filling call, so the glue tells "not merged" (0) from
  "merged" only after the second call.

What is left is stateful, not pure: the session store
(`bt.Store`) with its request queue and revision tracking, the
store-backed view rows/pickers/tab label, the ARexx dispatch
decision and `br.call_error` (embedded in `oc_call`). The Blood
FFI is stateless per call, so wiring these needs a Blood-side
persistent store, which is the GUI front-end port. The batch
queue (`oc_evq_*`) also stays in C: it owns `json_t*` state.

Verification at the end of the pass: `blood test` 120 pass,
`blood check` clean, `blood lint` only pre-existing advice,
`make BLOOD=1 test` and `make test` pass, and
`sh blood/aros.sh aros-x86_64-dell` passes (7 programs,
`aros_lint` 0 ERR) after `make aros-dell`. Nothing was run on
the Dell in this pass.
