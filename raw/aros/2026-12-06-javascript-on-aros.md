# JavaScript and TypeScript on AROS

> Source: contrib clone `build/contrib` (aros-development-team/contrib, commit bd0afa84, 2026-12-05), `development/libs/mozjs/mmakefile.src`; web search 2026-12-06: https://aros.sourceforge.io/introduction/ports.html, https://aminet.net/package/dev/lang/NodeAmiga, https://amitopia.com/?p=32789
> Collected: 2026-12-06
> Published: Unknown

## AROS contrib

- No TypeScript compiler, Node, Bun or Deno recipe in contrib (searched every `mmakefile.src` for typescript, nodejs, quickjs, duktape, bun, deno).
- `development/libs/mozjs/mmakefile.src` (Copyright (C) 2026, The AROS Development Team): "SpiderMonkey 128 ESR, Mozilla's JavaScript engine, built as static link libraries for the AROS SDK": `libmozjs128.a`, `libmozjs128-rust.a`, `include/mozjs-128`. Patch `mozjs-128.13.0-aros.diff`.
- Source: the standalone "mozjs" package cut from the Firefox ESR tree, the archive Wildfire Games publish for 0 A.D.
- Built with `./mach`; needs python 3 and the Rust crosstool (`--enable-rust`), so it is built only when the tree has one.
- AROS specifics from the recipe:
  - "the JIT compilers are on (x86_64, riscv64). Their code lives in one 140 MB block of ordinary memory (AROS memory is executable and there is no mmap()/mprotect()), allocated when the engine starts."
  - "no WebAssembly: its trap handling needs POSIX signal handlers with machine contexts."
  - no mmap(): GC chunks and array buffers come from posix_memalign(), through Mozilla's WASI code paths.
  - no position independent code (no GOT support in the AROS loader): `-fno-PIC`.
  - "built without the ECMAScript Internationalization API (no ICU inside), without the shell and the tests."
- The engine has no Node-style host API (files, processes, sockets, modules); a program embedding it supplies its own.

## Ports and elsewhere (web)

- The AROS ports pages list no JavaScript runtime.
- NodeAmiga (Aminet dev/lang, version 0.28.0): a JavaScript runtime "inspired by Node.js", written in C for classic Amiga (MC68000, AmigaOS 2.0+); also listed for MorphOS and AmigaOS 4. Tree-walking interpreter by default, experimental bytecode VM. No AROS build mentioned.
