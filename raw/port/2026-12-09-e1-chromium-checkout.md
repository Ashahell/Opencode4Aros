# E1 Chromium checkout prep — Chromium 156 / CEF 8078 (chromium-156-aros-cef)

Source: terminills/chromium-aros-patches branch `chromium-156-aros-cef`, file `PINS` and
`build/chromium.pin` in aros-web same branch.

## Prerequisites (host)
- Linux host with Git, Bash
- Chromium's `depot_tools` at revision `132599ebbd8d22d1b1bd5ea703a6d3bc493edd71`
- Adequate disk space (a Chromium checkout is tens of GB)
- ADT AROS cross-toolchain/SDK (from the SDK build in progress → `ci/sdk-freeze.sh`)

## Checkout steps (run in a dedicated lane/tree — NOT the QEMU lane)

```sh
# 1. depot_tools (pin it)
git clone https://chromium.googlesource.com/chromium/tools/depot_tools.git
cd depot_tools
git checkout 132599ebbd8d22d1b1bd5ea703a6d3bc493edd71
export PATH=$PWD/depot_tools:$PATH

# 2. Chromium checkout at the pinned base
mkdir chromium && cd chromium
fetch --no-history --no-android --no-ios --no-arm --no-chromium-ffmpeg src
cd src
git checkout 2ad9b7f5a86846e0b264090723a6a78964bb84c4   # . (root) pin

# 3. Pin dependency repos per PINS (each in its own subdir of src/)
#    v8, cef, third_party/{icu,webrtc,angle,...}, net/third_party/quiche/src
#    Use the URLs + commits from PINS above. checkout each at its pinned commit.

# 4. Apply the AROS patch queue
cd /path/to/chromium-aros-patches   # checked out at chromium-156-aros-cef
./apply.sh /absolute/path/to/chromium/src   # creates 'aros' branch at each pinned base, git am

# 5. Set CHROMIUM_SRC to the Chromium SRC directory (not its parent)
export CHROMIUM_SRC=/absolute/path/to/chromium/src

# 6. Build targets (aros-web build/README.md)
make -j8 CHROMIUM_SRC="$CHROMIUM_SRC" workbench-libs-v8
make -j8 CHROMIUM_SRC="$CHROMIUM_SRC" workbench-libs-uv
make -j8 CHROMIUM_SRC="$CHROMIUM_SRC" workbench-libs-node
```

## Notes
- `apply.sh` checks for tracked edits, in-progress git operations, existing `aros` branch —
  use a dedicated checkout
- Replaying patches creates new commit IDs; compare Git tree IDs with `EXPORT.json`
- Do NOT run `gclient sync` after patching (restores unpatched DEPS revisions)
- `build/chromium.pin` (aros-web) may warn about a replayed checkout vs original dev commit IDs
- V8 and CEF require matching engine archives and configured output paths
- Node's source archive is staged in the ADT `PORTSSOURCEDIR` and patched by its fetch target
- The 156 migration is "not yet release validated"; aros-web README says the root (Chromium 124)
  baseline is the retained, validated one — consider starting E1 from Chromium 124 if 156
  proves unstable
