# The oc_update string decisions wired into the BLOOD=1 build

> Source: project work log, 2027-01-02
> Collected: 2027-01-02
> Published: 2027-01-02

Wiring `blood/bu.blood` into the app build: `bu_version_cmp`, `bu_host_check`, `bu_cfg_field`, `bu_cfg_check` and `bu_feed_url` exports over byte cores (`version_cmp_b`, `host_check_b`, `feed_url_b`, `atoi_b`), `blood/glue_update.c` presenting `oc_update_cfg_set`, `oc_update_feed_url`, `oc_version_cmp` and `oc_update_host_check` with the lock and trap check, and the C left out under `OC_BLOOD`. The FFI path never goes through `into_str_lossy` (it leaked its scratch buffer on invalid UTF-8, failing `replay_update` under LeakSanitizer). Feed parsing, downloads, the signed message and verification stay in C. `blood/aros.sh` builds `glue_update.o` into the Blood link line, since it already rebuilds `oc_update.o` with `-DOC_BLOOD`.

Verification: `cd blood && blood test bu` passes (6 tests); `make BLOOD=1 test` and `make test` both pass. Committed on branch `blood` as `6ed035a`.
