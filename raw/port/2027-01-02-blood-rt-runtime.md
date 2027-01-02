# The pure half of oc_rt in Blood

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

`blood/br.blood` ports the pure half of `ocore/src/oc_rt.c`: percent-escaped path/query building as plain `str` (unreserved bytes kept, others `%XX` uppercase hex; `query` adds `?`/`&` and skips absent values), and the scalar decoders/encoders for generated protocol code over `bj.Doc` instead of jansson. `dec_int` keeps the C's rule that a real is an integer only when whole and within the JS safe range (±9007199254740992), and `enc_number` keeps integral values strictly inside that range as integers. `bj.blood` gained `Doc.num_text` so `dec_int` keeps the integer/real distinction and big integers exact. The arena and `oc_call` stay in C (pointers and the transport hook).

Tests mirror `tests/unit/test_rt.c`: the escaping example (`/api/x/a%20b%2F%C3%A9~?q=1%262&z=`), scalar decode, type mismatches refused, and encoding. `cd blood && blood test` passes (56 tests), `blood check` is clean on `br.blood` and `bj.blood`; lint shows only the expected `unwired_export` warnings. Committed on branch `blood` as `fa41304`.
