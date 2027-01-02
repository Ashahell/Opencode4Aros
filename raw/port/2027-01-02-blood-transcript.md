# The transcript builder in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bv.blood` gained `oc_view_transcript` (with `oc_view_tool` and `oc_view_anchor_at`): user/assistant/synthetic/shell/compaction/agent-switched/idle rendering, tool cards with per-tool toggles (flipping the full-output flag), reasoning folded to a first line with a char count or expanded under the reasoning flag, and line anchors (first, end, tool id) counted from the start of the returned string, as the C counts only what the call adds. The store-backed rows and pickers stay in C.

Tests mirror `tests/unit/test_view.c`'s `transcript` cases, including the full `TRANSCRIPT` fixture, the toggles/anchors checks (first card at lines 12-27, 15 lines), and the full-output toggle. `cd blood && blood test` passes (72 tests), `blood check` is clean on `bv.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `cc487f0`.
