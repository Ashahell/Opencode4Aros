# oc_ws_url in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/bw.blood` ports `oc_ws_url` from `ocore/src/oc_ws.c`: an http(s) base becomes ws/wss, the path joins the base's prefix (no doubled slash), and the base's query pairs are kept with the first matching query pair replacing them (later duplicates dropped) and new keys appended, keys and values percent-escaped via `br.put_escaped`. Bad schemes, missing `://`, and an empty authority are refused.

Tests mirror `tests/net/test_ws.c`'s `urls` cases, plus ws/wss bases, fragments, an absent path, and an absent value. `cd blood && blood test` passes (71 tests), `blood check` is clean on `bw.blood`; lint shows only the expected `unwired_export` warning. Committed on branch `blood` as `cf822b0`.
