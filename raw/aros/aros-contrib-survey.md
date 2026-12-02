# AROS-contrib tree survey

> Source: https://github.com/aros-development-team/contrib/tree/4e7036822ead7fe8b594575cf810b3144099b7f4
> Collected: 2026-12-02
> Published: Unknown

Commit: 4e7036822ead7fe8b594575cf810b3144099b7f4 (Mon Nov 30 13:06:56 2026 +0000)

- development/libs: boost brotli cairo curl fontconfig gc harfbuzz icu jansson libiconv libini libode libpsl libsndfile libsvgtiny libxml2 libxslt lz4 openssl physfs sqlite3 t1lib woff2 xerces-c 
- development/compilers: false lcc lua nasm tcc tcc-0.9.19 vbcc 
- development/rust/crates: aros atomicwrites-0.4.4-aros.diff copypasta-0.8.2-aros.diff cpal-0.16.0-aros.diff errno-0.3.14-aros.diff filetime-0.2.26-aros.diff fontique-0.11.1-aros.diff glutin-0.32.3-aros.diff iced-0.14.0-aros.diff iced_tiny_skia-0.14.1-aros.diff kiddo-5.2.3-aros.diff libc-0.2.185-aros.diff libloading-0.7.4-aros.diff libloading-0.8.9-aros.diff libloading-0.9.0-aros.diff libsqlite3-sys-0.35.0-aros.diff mio-1.2.4-aros.diff mmakefile.src naga-27.0.3-aros.diff naga-30.0.1-aros.diff naga-types-30.0.1-aros.diff num_cpus-1.17.0-aros.diff open-5.4.4-aros.diff polling-3.11.0-aros.diff quinn-udp-0.5.14-aros.diff raw-window-handle-0.6.2-aros.diff ring-0.17.14-aros.diff rustix-1.1.5-aros.diff socket2-0.5.10-aros.diff socket2-0.6.5-aros.diff stacker-0.1.22-aros.diff tokio-1.53.2-aros.diff wgpu-27.0.1-aros.diff wgpu-30.0.1-aros.diff wgpu-core-27.0.3-aros.diff wgpu-core-30.0.1-aros.diff wgpu-core-deps-windows-linux-android-27.0.0-aros.diff wgpu-core-deps-windows-linux-android-30.0.1-aros.diff wgpu-hal-27.0.4-aros.diff wgpu-hal-30.0.1-aros.diff window_clipboard-0.5.1-aros.diff winit-0.30.13-aros.diff 
- development/gui: chocolatecastle muibuilder pui 
- Networking/Apps: aaedt AiRcOS amosaic MarranoFTP mmakefile.src openssh OWB telnet tinyirc122 traceroute wget 
- Networking/libs: caf libpcap libvncserver 
- Networking/Stacks: lwip mmakefile 
- workbench/classes/mui: BWins commonaros mailtext mmakefile.src popph thebar toolbar urltext 
- workbench/libs: desktop lcms2 mpega thread xad 
- gnu: abc-shell autoconf automake bc binutils bison coreutils cpuid diffutils ed findutils flex FriBidi gawk gcc gettext gmp grep gzip indent isl m4 make mpc mpfr patch pdksh README.md sed tar termcap which xorriso 
- SDL2: main README.md SDL2_image SDL2_mixer SDL2_ttf 
- SDL3: main README.md SDL3_image SDL3_ttf 
- sqlite3: alter.c art attach.c auth.c AUTHORS btree.c btree.h build.c callback.c common.tcl date.c delete.c experimental.c expr.c func.c hash.c hash.h insert.c keywordhash.h last_change legacy.c lempar.c main.c main.mk md5.c mkopcodec.awk mkopcodeh.awk mmakefile.src opcodes.c opcodes.h os_aros.c os_aros.h os_common.h os.h os_test.c os_test.h pager.c pager.h parse.c parse.h parse.out parse.y pragma.c prepare.c printf.c random.c README select.c shell.c spec.template sqlite3.1 sqlite3.def sqlite3.h sqlite3.pc.in sqlite.h.in sqliteInt.h sqlite.pc.in table.c tags tclinstaller.tcl tclsqlite.c test tokenize.c tool trigger.c update.c utf.c util.c vacuum.c vdbeapi.c vdbeaux.c vdbe.c vdbe.h vdbeInt.h vdbemem.c VERSION where.c www 

## Library versions (from mmakefile.src)
- BROTLI_VERSION := 1.1.0
- ICU_PKGVERSION := $(ICU_VERSION)
- ICU_PKGVERSION := $(subst .,_,$(ICU_VERSION))
- ICU_VERSION := $(ICU_MAJOR).$(ICU_MINOR)
- JANSSON_VERSION := 2.14.1
- LZ4VERSION      := 1.10.0
- OPENSSL_VERSION=$(OPENSSL_RELEASE).1

## development/rust/README.md
# Rust crates for AROS programs

Rust programs in the tree are built with the Rust crosstool
(`configure --enable-rust`, `tools/crosstools/rust`). The crates.io crates
that need AROS changes are kept in two stores, fetched and patched once and
put in place of the crates.io versions through generated cargo config files
(cargo merges the `[patch.crates-io]` tables of every `--config` file it is
given):

* `tools/crosstools/rust/crates`: what every Rust program needs (`libc` with
  its AROS module, `getrandom`, `parking_lot_core`) and the crates mesa's NAK
  compiler is built from. Target `rust-crates-config` (fetches them and
  writes `$(RUST_CRATES_CONFIG)`), cargo runs with `$(RUST_CARGO)`
  (`tools/crosstools/rust.cfg`).
* `contrib/development/rust/crates` (this directory): application crates -
  `tokio`/`mio`/`socket2`/`errno` (an async runtime whose I/O driver waits
  in bsdsocket's `WaitSelect()`, woken by an exec signal), `libloading`, `iced`
  and `iced_tiny_skia`, `fontique`; the window and graphics crates (`winit`
  on Intuition, `raw-window-handle`, `glutin`, `wgpu`/`wgpu-core`/`wgpu-hal`
  with a GLA backend, `naga`; wgpu 27 for Veloren and wgpu 30 with
  `naga-types` for SolidCraft's egui 0.36), `cpal` on AHI and the system crates the
  cargo ports need (`polling`, `socket2` 0.5, `quinn-udp`, `filetime`,
  `open`, `libsqlite3-sys`, `num_cpus`, `stacker`, `ring`, `rustix`, `kiddo`,
  `copypasta`, `window_clipboard`, `atomicwrites`, `libc` 0.2.185 for
  alacritty) - and the AROS-only crates in `crates/aros`. An edited diff
  replaces its crate's unpacked tree on the next build
  (`contrib-rust-crates-refresh`). Target `contrib-rust-crates-config` (fetches them and
  writes `$(CONTRIB_RUST_CRATES_CONFIG)`), cargo runs with
  `$(CONTRIB_RUST_CARGO)` (`contrib-rust.cfg`). Cargo refuses a `[patch]`
  entry whose path does not exist, so a config target fetches every crate of
  its store; a program that does not use one only gets a warning.

Both unpack into `$(PORTSDIR)/rust-crates`; the archives are kept in
`$(PORTSSOURCEDIR)/rust-crates`, and the rest of a program's dependencies in
the shared cargo home `$(PORTSSOURCEDIR)/cargo-home` (one `cargo fetch` per
program snapshot, the one step that needs the network; builds then run with
`--offline`).

## The AROS-only crates (`crates/aros`)

* `iced_aros`: a shell for iced 0.14 programs - one Intuition window
  (`c/aros_shell.c`: IDCMP input, keymap.library, cybergraphics blits, the
  FTXT clipboard, timer.device), the tiny-skia renderer through its headless
  path, iced's program loop with tasks and subscriptions on the program's
  tokio executor. The patched `iced` crate uses it in place of `iced_winit`
  on AROS, so an iced program needs no source changes for the window itself.
  The program loop runs on a thread with a 64 MB stack. Test hooks:
  `ICED_AROS_SCREENSHOT=<file.png>` (with `ICED_AROS_SCREENSHOT_AFTER=<ms>`)
  writes the window and asks the program to close; `ICED_AROS_AUTOCLICK=
  <ms>:<x>,<y>[+...]` clicks; `ICED_AROS_TRACE=1` logs the loop's waits.
* `rfd-aros`: `rfd`'s `AsyncFileDialog`/`FileDialog`/`AsyncMessageDialog`/
  `MessageDialog` on asl.library file and drawer requesters and
  intuition.library's EasyRequest.

## Writing a port

A program's mmakefile fetches its upstream snapshot with `%fetch`, depends
on `rust-crates-config` and `contrib-rust-crates-config`, writes its own cargo config with `%rust_cargo_config`
(its own patches, the target linker, its target directory, `AROS_CC`/
`AROS_AR` for build scripts), fetches its dependencies once with
`%rust_cargo_fetch` (which first moves the program's `Cargo.lock` to the
stores' crate versions, since cargo only takes a `[patch]` entry whose
version is the locked one), runs
`cargo build --offline --release --target $(RUST_TARGET_TRIPLE)` with
`$(CONTRIB_RUST_CARGO) --config <its config>`, and copies the result.
`ports/graphics/photocraft`, `ports/graphics/solidcraft`, `ports/audio/maolan`
and `games/RPG/veloren` are the examples; what still has to live with a program are its own upstream diff and
the crates only it uses.

Two things every port runs into: a process may only call `exit()` on its
main task (posixc's `exit()` returns into the startup context on that task's
stack), and pthread.library's exit handler waits for every thread, so a
program must end its thread pools before `main` returns.
