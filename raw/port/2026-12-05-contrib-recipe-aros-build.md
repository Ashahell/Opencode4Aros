# The OpenCode contrib recipe built in an AROS tree

> Source: project work log (this repository): build/aros-build*.log, build/aros-configure.log, dist/contrib/Networking/Apps/OpenCode/mmakefile.src; AROS core (aros-development-team/AROS, shallow clone, commit f4ce436d) with contrib (commit cda71d6f)
> Collected: 2026-12-05
> Published: 2026-12-05

## Setup

- Approved by the owner ("Yes, full AROS build").
- `git clone --depth 1 --recurse-submodules --shallow-submodules` of AROS core into `build/aros-core` (head `f4ce436d build minizip from zlib's contrib`, 1.9G). The contrib clone was copied to `build/aros-core/contrib` and the recipe to `contrib/Networking/Apps/OpenCode`, as the nightly's contrib stage does (`mv $(AROSCONTRIBSRCDIR) $(AROSSRCDIR)/contrib`, then `make contrib`).
- 0.8.2 is not released, so `OpenCode-0.8.2-src.tar.gz` (981690 bytes, `git archive` of the working tree) was put in the ports folder; fetch tried that folder first (`Trying /home/.../aros-ports/...`).
- `configure --target=pc-x86_64 --with-portssources=... --with-aros-toolchain-install=...` in `build/aros-pc`: "Configuration complete!"; only meson was missing.

## Builds of `make -j8 contrib-networking-apps-opencode`

Only the recipe's metatarget was built, not the whole of AROS, so the libraries that a full core build makes first were missing one at a time:

1. Cross toolchain (gcc 10.5.0), jansson and openssl's libraries built; linking openssl's `openssl` program failed with `cannot find -lposixc`, `-lstdcio`, `-lstdc`, `-lmuimaster` and more. Only 28 `.a` files were in `AROS/Developer/lib`. contrib's openssl recipe lists no `linklibs` dependency.
2. `make includes linklibs` first did not make them: module link libraries come from `linklibs-<module>` targets (`#M%(build_abi)- linklibs-%(modname): %(mmake)-linklib` in config/make.tmpl).
3. `make linklibs-stdc linklibs-muimaster ...` (26 targets from the error list) built them; `linklibs-bsdsocket` does not exist ("Nothing known about target linklibs-bsdsocket").
4. openssl then built; curl's configure failed: "C compiler cannot create executables", from `cannot find -latomic` (`TARGET_LIBATOMIC = yes`; gcc's libatomic is built by `linklibs-libatomic`).
5. With libatomic, curl's configure failed with "--with-openssl was given but OpenSSL could not be detected", from `cannot find -lz` (zlib's module is `z1`: `linklibs-z1`).
6. curl built (`libcurl.a`); its `development-curl-fixconfig` step failed writing `$(AROS_ENVARC)/SYS/Packages/Curl`, whose folder a core build makes. The folder was created in the build tree.
7. The recipe's own code: `opencode.c:31:10: fatal error: proto/application.h: No such file or directory`. The `includes` metatarget does not make application.library's headers.
8. The recipe now also depends on `workbench-libs-application-includes`. The build ended with `rc=0`.

## Result

- `AROS/Extras/Networking/Apps/OpenCode`: OpenCode 11210384 bytes, ocworker 10935328, OCUpdate 10917008, LICENSE, OpenCode.readme, `Catalogs/deutsch/OpenCode.catalog` (4368 bytes) and `Catalogs/nederlands/OpenCode.catalog` (4236 bytes).
- `$VER: OpenCode 0.8.2 (04.12.2026)`. The log held 4 warnings, all FlexCat's ellipsis notes for MSG_CONN_CONNECTING and MSG_CONN_RECONNECTING; gcc gave none for the C sources.
- Catalog strings: deutsch 130 and nederlands 127, none different from catcomp's.
- `ci/aros-gates.sh` on the three programs: `r12=0 pthread=1`. The project's gate forbids libpthread because older guests' stdc.library may lack `__stdc_set_taskexit`; a contrib build ships with the stdc.library of the same AROS build, so that reason does not apply there. curl from contrib pulls libpthread in.
- Not done: running the programs; that needs a full AROS system built from this tree.

## Run on AROS built from the same tree

- `make -j8 && make -j8 distfiles` in `build/aros-pc` ended with `rc=0`: `distfiles/aros-pc-x86_64.iso` (799236096 bytes) with `Extras/Networking/Apps/OpenCode`.
- Test edits in the build tree only (removed afterwards, ISO rebuilt without them): `debug=serial` on the first GRUB entry, and an `S:User-Startup` that runs the programs with output to `DEBUG:`. QEMU: `-enable-kvm -cdrom ... -nic user,model=e1000,ipv6=off -serial file:...`, a separate instance (`oc_contrib_test`), not the project's lane.
- First boot: AROS printed `64-bit build. Compiled Dec  5 2026`; `Version` printed `OpenCode 0.8.2 (12/04/26)`; then nothing. A QEMU screen dump showed an OCUpdate requester: "Unable to open bsdsocket.library version 4 or later", with "Exit OCUpdate". The ISO boots without a TCP/IP stack.
- The project's own builds behave the same: `llvm-nm` shows `_STI_200_openSockets` and `_STD_200_closeSockets` (AROS net.lib's autoinit, which opens bsdsocket.library at program start when the program references `SocketBase`) in `build/aros/app/OCUpdate` and in the contrib OCUpdate. None of the three programs starts on AROS without a running stack; the project's test machines always run one.
- Starting AROSTCP for the test: a copy of only the AROSTCP program in RAM: did not start (this AROSTCP loads `inet.prot`, `transport.prot` and other modules from the `Libs` folder beside it); `Run >DEBUG:` gave "Run: filesystem action type unknown". `Copy SYS:System/Network/AROSTCP RAM:net ALL`, `interfaces` with `net0 DEV=DEVS:Networks/e1000.device UNIT=0 IP=10.0.2.15 NETMASK=255.255.255.0 UP`, `static-routes` with `DEFAULT GATEWAY 10.0.2.2`, and `Run >NIL: RAM:net/C/AROSTCP` worked: `[AROSTCP] net0 is now online.`, `OCTEST arostcp rc=0`.
- A throwaway `opencode serve` on 127.0.0.1:4199 with its own password (stopped afterwards; the password file was deleted).
- Results on the serial log:
  - `OCUpdate STATUS HOST=2.4.4`: `installed 0.8.2, target aros-x86_64, channel stable`, `works with OpenCode servers 2.4.0 to before 2.5.0`, `server 2.4.4: in range`; `rc=0`.
  - `ocworker` without arguments: `rc=2` (its usage exit; the usage goes to stderr, which was not redirected).
  - `OpenCode http://10.0.2.2:4199 PASSWORD=... SECS=30 LANG=deutsch`: `PASS desktop: connected, 200 sessions, 14 projects, 2 agents, 61 models, 10 commands, ...`, `server 2.4.4 in range, lang deutsch: _Neue Sitzung`; `rc=0`.
- libpthread, linked through contrib's curl, caused no problem on this system.
