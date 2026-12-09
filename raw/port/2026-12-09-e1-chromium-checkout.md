# E1 Chromium 156 checkout — exact procedure (CHROMIUM src lane)

Lane dir: /home/miller/Work/Opencode/build/e1-lane/chromium

## 1. depot_tools (pinned)
```
git clone --filter=blob:none https://chromium.googlesource.com/chromium/tools/depot_tools.git
cd depot_tools
git checkout 132599ebbd8d22d1b1bd5ea703a6d3bc493edd71   # from snapshot PINS / third_party/depot_tools
export PATH=$PWD/depot_tools:$PATH
```

## 2. Chromium checkout (in progress, background PID 976339)
```
mkdir chromium && cd chromium
export PATH="/home/miller/Work/Opencode/build/e1-lane/depot_tools:$PATH"
fetch chromium --nohistory
cd src
git checkout 2ad9b7f5a86846e0b264090723a6a78964bb84c4   # root pin from snapshot PINS
```

## 3. Pin dependency repos (from snapshot `upgrade/156/snapshot/PINS`)

| Path | URL | Commit |
|---|---|---|
| . (root) | https://github.com/chromium/chromium.git | 2ad9b7f5a86846e0b264090723a6a78964bb84c4 |
| net/third_party/quiche/src | https://quiche.googlesource.com/quiche.git | a1628192cf32ba40d21e0dd80f485d68c24ff87a |
| third_party/angle | https://chromium.googlesource.com/angle/angle.git | f10470c77e4810ece55cbe8e08469a31610e92f4 |
| third_party/boringssl/src | https://boringssl.googlesource.com/boringssl.git | 2ea3200c3a3ec176613ab7a0b9a4ffc6db846120 |
| third_party/dawn | https://dawn.googlesource.com/dawn.git | 8bc8ddaf2862f417b8b4e3ffc016adcc8f37ac04 |
| third_party/depot_tools | https://chromium.googlesource.com/chromium/tools/depot_tools.git | a07c06fe67a1a9d64ac4728df3a11c1ceb0cf73e |
| third_party/ffmpeg | https://chromium.googlesource.com/chromium/third_party/ffmpeg.git | 9db86ce5b5b454dfc96c435f9f0723012980c37f |
| third_party/flac | https://chromium.googlesource.com/chromium/deps/flac.git | e7108e2ed031547c3759217819a032065c820d73 |
| third_party/google_benchmark/src | https://chromium.googlesource.com/external/github.com/google/benchmark.git | 8abf1e701fbd88c8170f48fe0558247e2e5f8e7d |
| third_party/icu | https://chromium.googlesource.com/chromium/deps/icu.git | c670d124c9b6aa92c0b492cf543808300e0e6103 |
| third_party/libaom/source/libaom | https://aomedia.googlesource.com/aom.git | 016144ea8b8b84b9cfa1c3fba56227b2d3471229 |
| third_party/libjpeg_turbo | https://chromium.googlesource.com/chromium/deps/libjpeg_turbo.git | 640f254ad0fa03f6b1f29f89b7dd9366f2f6e533 |
| third_party/libvpx/source/libvpx | https://chromium.googlesource.com/webm/libvpx.git | de61454cf81594d5927899da122fc53dcc4a846e |
| third_party/openscreen/src | https://chromium.googlesource.com/openscreen | a515d3a249e7411fa251a27125815a06a2d73862 |
| third_party/pdfium | https://pdfium.googlesource.com/pdfium.git | c97f02a3519c99d5969514970fd8186318cdb2b0 |
| third_party/perfetto | https://chromium.googlesource.com/external/github.com/google/perfetto.git | 403906f4adfbf287a02e5546f8430dcc9d56b649 |
| third_party/skia | https://skia.googlesource.com/skia.git | ea1e651d7a105f5ca327dfd65d28957957279e2e |
| third_party/sqlite/src | https://chromium.googlesource.com/chromium/deps/sqlite.git | ba8c54c83337618a9f15dd368a267e46b672fc84 |
| third_party/tflite/src | https://chromium.googlesource.com/external/github.com/tensorflow/tensorflow.git | 9edd58f895c58c3db484a9e39ab2e953baca4bca |
| third_party/webrtc | https://webrtc.googlesource.com/src.git | 19576e37870bfe5a0a910a32f98ff411f722f43a |
| v8 | https://chromium.googlesource.com/v8/v8.git | 6500240d220d9eaba51ea0012f60e926fe4b6472 |
| cef | https://github.com/chromiumembedded/cef.git | 6028375a4532fb89d23b58635f5c0d3a82c93959 |

Each dependency is a git submodule under src/. Checkout each at its pinned commit before applying patches.

## 4. Apply the snapshot queue
```
cd /home/miller/Work/Opencode  # or wherever chromium-aros-patches is cloned
git checkout chromium-156-aros-cef
./apply.sh /home/miller/Work/Opencode/build/e1-lane/chromium/src
```

apply.sh reads upgrade/156/snapshot/PINS, verifies clean checkouts, creates `aros` branch at each pinned base, and `git am`s each patch (src.patch, v8.patch, cef.patch, angle.patch, etc.).

## 5. Build V8 monolith (for v8.library)
```
export CHROMIUM_SRC=/home/miller/Work/Opencode/build/e1-lane/chromium/src
export CHROMIUM_OUT=/home/miller/Work/Opencode/build/e1-lane/chromium-out
mkdir -p "$CHROMIUM_OUT"
cp config/native-browser.gn.example "$CHROMIUM_OUT/args.gn"
# edit args.gn: toolchain + sysroot paths -> our frozen SDK (build/sdk)
export CHROMIUM_GN_ARGS="$(cat "$CHROMIUM_OUT/args.gn")"
JOBS=8 ./scripts/build-chromium.sh "$CHROMIUM_SRC" pc-x86_64 "$CHROMIUM_OUT"
```
Produces `out/aros-v8-library156/obj/v8/libv8_monolith.a` — needed by `workbench-libs-v8`.

## 6. Then: workbench-libs-v8 → workbench-libs-node-v8 → workbench-libs-node
mmake targets from aros-web build system. V8 output default: `out/aros-v8-library156`.

## Notes
- Do NOT run `gclient sync` after patching (restores unpatched DEPS revisions)
- apply.sh refuses if `aros` branch already exists or tracked edits present
- `--nohistory` = shallow clone (smaller, faster)
- The 156 migration is snapshot 793, not an RC; root queues retain Chromium 124
