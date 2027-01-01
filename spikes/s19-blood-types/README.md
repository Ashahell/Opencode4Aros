# s19: API types in Blood

`gen.py` writes the API types reachable from chosen schemas as Blood source, using `tools/ocgen`'s
reading of the OpenAPI document. `build.sh NAME ROOT...` builds them on Linux and runs `difftest`,
which gives every test document to the C types and the Blood types and compares what they refuse and
what they write. `bench.c` measures speed and stack. Generated files and results go to `build/s19`.

Differences from the C types, by choice: unknown fields are dropped (the C keeps them for writing
back), a key given twice is refused (the C takes the last), and nesting stops at 128 levels.
Not supported: types that contain themselves, and unions inside unions (both stay raw JSON or stop
the generator). Nothing uses these types yet.
