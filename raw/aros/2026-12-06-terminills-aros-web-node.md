# Terminills: Chromium, Node.js and Electron for AROS

> Source: https://github.com/terminills/chromium-aros-patches (README, file tree; created 2026-09-25, pushed 2026-11-30); https://github.com/terminills/aros-web (README, docs/status.md dated October 21, 2026, file tree; created 2026-09-24, pushed 2026-11-29). Read with `gh api` on 2026-12-06.
> Collected: 2026-12-06
> Published: 2026-10-21

## chromium-aros-patches

- "This repository carries the AROS port of **Chromium 124.0.6367.0** as ordered Git patches for Chromium, V8, CEF and their dependencies." Not a checkout or a browser binary.
- The October 21, 2026 export: native Intuition/Ozone integration, AROSTCP networking, AHI audio, VHI camera capture, memory-management changes, ANGLE GL backend work.
- "The source queue now has 689 patches"; 797 `.patch` files in the repository in all.
- Tested browser configuration: software rendering and single-process mode; process sandboxing not established.
- Camera and microphone: a UGREEN Camera 2K through VHI and 48 kHz stereo microphone through AHI in QEMU USB passthrough; 175 frames over 226 seconds (about 0.77 fps).
- No license file in the repository (GitHub reports none); upstream licenses are kept.

## aros-web

- Description: "AROS web stack: V8, Node.js, libuv, CEF and Electron as AROS libraries".
- "Node is **22.23.1**."
- Components: `libs/v8` (resident V8 library), `libs/node-v8` (ABI bridge between Node and the external V8), `libs/uv` (`uv1.library`: native event loop, file I/O, networking, process and task adapters), `libs/node` (native Node runtime, Node 22 patches and npm integration), `libs/cef-blink`, `libs/cef`, `libs/electron` (Electron-compatible API bridge), `tools/ElectronShell`, `devs/consoleng` (Console NG terminal device), `tools/dosbash` ("AmigaDOS shell adapter for callers expecting a bash-like entry point").
- "This is an **ADT AROS source component**, not a standalone CMake or npm project." Built inside an ADT tree at `external/aros-web`; needs a prepared Chromium checkout.
- Test files include `build/tests/actions/node-net-smoke.txt`, `node-spawn-smoke.txt`, `node-tty-smoke.txt`, `build/tests/electron/claude-code-native-shim.cjs`, `claude-code-sdk-bootstrap.mjs`, and app icons for VS Code and GitHub Desktop.
- Status page: validation was in a native x86-64 ADT AROS guest in QEMU. "No full SDK/browser/CEF/Node/Electron rebuild was performed just to publish these sources and READMEs." A unified Chromium/Node/Electron engine with application isolation is future work. No binaries published; no license file (GitHub reports none).

## Relevance to the OpenCode port (our note)

- The upstream monorepo snapshot lists `@effect/platform-node` and `@effect/sql-sqlite-node` next to the Bun packages, and a `fix-node-pty` postinstall. Whether the OpenCode server runs on plain Node, and on this Node, is not checked. It would also need node-pty and a native SQLite module on AROS.
