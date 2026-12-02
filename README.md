# OpenCode for AROS

A native AROS client for [OpenCode](https://github.com/anomalyco/opencode) 2.x, written in C.

The OpenCode engine keeps running on a host (Linux, macOS, a LAN box or the cloud). AROS gets:

- **OpenCode**: a Zune desktop app (sessions, streaming chat, tools, permissions, diffs).
- **OpenCode-Machine**: a worker so the agent can read AROS files and run AROS commands.
- **OpenCode-Update**: a launcher that keeps the install current.

All three sit on `ocore-c`. Its protocol layer is generated from upstream's `openapi.json` by `tools/ocgen`, so each upstream release becomes an AROS build with little hand work.

Status: Phase 1 (foundations). See [PLAN.md](PLAN.md) and the project wiki at [wiki/index.md](wiki/index.md).

## Layout

| Path | What |
|---|---|
| `upstream/` | git submodule, anomalyco/opencode at the pinned release tag |
| `tools/ocgen` | OpenAPI to C generator (Python, build host only) |
| `tools/apidiff` | API diff between two upstream tags |
| `ocore/` | the C client library; `ocore/gen` is generated and committed |
| `tests/` | unit tests, replay fixtures, fuzz targets, AROS runners |
| `spikes/` | Phase 0 feasibility probes |
| `ci/` | AROS cross toolchain wrapper, dependency build, QEMU lane |
| `raw/`, `wiki/` | project knowledge base |

## Build

```sh
git submodule update --init
make test          # Linux: unit + replay tests under ASan/UBSan
make fuzz          # Linux: libFuzzer targets (clang)
make gen-check     # regenerate ocore/gen and fail on any diff
make aros          # cross build for AROS x86_64 (needs build/sdk and build/deps)
make lha           # AROS release archive
```

The AROS build needs the frozen SDK (`ci/sdk-freeze.sh`) and the cross-built dependencies (`ci/build-deps.sh`). See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

MIT, like upstream. Code in `ocore/gen` is generated from upstream's MIT-licensed `openapi.json`.
