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
