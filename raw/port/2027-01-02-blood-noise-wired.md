# The oc_noise pure helpers wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

Wiring `blood/bq.blood` into the app build: `bq_nonce96`, `bq_proof_msg`, `bq_ct_eq` and `bq_valid_name` exports (byte in, length out), `blood/glue_noise.c` presenting the four file-local helpers with the same signatures the C statics had, and the statics left out under `OC_BLOOD` (extern declarations in their place). The Noise handshake, X25519, AES-GCM and Ed25519 stay in C. `test_noise`, `ocworker`, `replay_link` and `replay_update` now link the glue under `BLOOD=1`.

Verification: `cd blood && blood test bq` passes (3 tests); `make BLOOD=1 test` and `make test` both pass. Committed on branch `blood` as `2735d7a`.
