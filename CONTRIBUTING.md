# Contributing

## Language and scope

- Everything that runs on AROS is C (gnu99). Build-host tools (`tools/`) may be Python 3.
- Never edit `ocore/gen` by hand. Change `tools/ocgen`, run `make gen`, commit both.

## AROS C rules

- **Pointer-sized integers:** use `IPTR`/`SIPTR`, never `ULONG`, for anything that may hold a pointer (tag values, method arguments).
- **No `fork`, `mmap` or signals:** there is no `fork` (use exec tasks or `SystemTags`), no `mmap`, and no POSIX signals. Break with `SIGBREAKF_CTRL_C`.
- **Paths:** `VOL:name` and `VOL:dir/name`, never `VOL:/name`. Do not assume a `/` root.
- **Libraries:** no C++-style constructors, and no work at load time. Initialise lazily on first use.
- **libpthread:** never link it. `ocore/src/oc_aros_tls.c` covers what curl needs. `make aros` fails if `__pthread_Init_Func` appears.
- **ABI:** clang 20 for AROS ABI v1 via `ci/x86_64-aros-cc` (`-mcmodel=large -mno-red-zone`). The library base is the last C argument. `make aros` fails if `mov %rax,%r12` appears in any output.
- **Allocators:** free memory with the allocator that made it (`FreeVec` for `AllocVec`, `CodesetsFreeA` for codesets results, `json_decref` for jansson).
- **Arenas:** everything decoded from a response lives in one `oc_arena`. Free it with one `oc_arena_free()`.
- **Starting programs on AROS:** run test binaries directly, not with `Run` (open issue on the Dell, see PLAN.md).

## Tests

- New C code gets a unit test in `tests/unit`. Run `make test`, which builds with ASan and UBSan. The tests must pass clean.
- Parsers and decoders get a fuzz target in `tests/fuzz`.
- Protocol behaviour gets a replay fixture in `tests/fixtures` (see `tests/README.md`).

## Wiki

New findings go into `raw/` (as measured, unchanged) and are compiled into `wiki/`. See `wiki/index.md`.
