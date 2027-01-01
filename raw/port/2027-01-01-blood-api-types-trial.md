# API types generated in Blood, a trial

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

Spike s19 (`spikes/s19-blood-types`): `gen.py` writes the API types reachable from chosen schemas as Blood source, from the same reading of the OpenAPI document as `tools/ocgen`. Two sets: ten session and message types, and `V2Event` (in C 304 structs, 18 enums, 8 unions).

Finding before the trial: **nothing in the product uses the generated C.** `ocore/gen` is 57508 lines; only tests use it. The released 1.0.4 OpenCode, ocworker and OCUpdate for aros-x86_64 hold 0 generated decoders. The app, core and worker read JSON with jansson directly. The C outside `ocore/gen` is 14425 lines.

## Comparison with the C types

Documents: recorded objects, documents made from the schema, damaged copies. Both sides decode and encode again; they must refuse the same documents and write the same JSON. The C was changed in one way: structs forget their source document, so both write only known fields.

| Run | Decodes | Differed |
|---|---|---|
| Linux, session types | 234270 | 0 |
| Linux, `V2Event` | 15427 (8202 accepted) | 0 |
| AROS in QEMU, session types, each target | 29280 | 0 |
| AROS in QEMU, `V2Event`, each target | 3856 (2088 accepted) | 0 |

Planted faults: 3.5 taken as an integer, 8 differ; a misspelt field name, 3786 differ; null taken as absent, 10 differ.

## Measured on Linux

Accepted documents only, read, decode, encode, write, best of 10; the C unchanged, so it also keeps unknown fields and Blood does not.

| Type | C | Blood | Stack C | Stack Blood |
|---|---|---|---|---|
| `V2Event` | 59.92 ms | 8.94 ms | 11704 | 19312 |
| `Session.Info` | 25.54 ms | 1.88 ms | 10712 | 15440 |
| `Session.Message.Assistant` | 30.04 ms | 2.19 ms | 11384 | 20560 |

Stack varied between runs, up to 24600 for Blood and 14840 for C.

Generated source for `V2Event`: 3652 lines, built in 7560 ms; the C decoders and encoders for it are 14852 lines. Program code: C 293178 bytes; Blood 2692718, with `--opt z` 1457476. For the ten session types Blood takes 724124, with `--opt z` 428343.

Differences by choice: unknown fields dropped, a key given twice refused, nesting stops at 128 levels. Not supported: types that contain themselves, unions inside unions.
