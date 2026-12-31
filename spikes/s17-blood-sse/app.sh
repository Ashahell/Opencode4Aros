#!/bin/sh
# app.sh TARGET - link the AROS app and the live stream test with the Blood parser in place of
# the C one. TARGET: aros-x86_64 (after `make aros`) or aros-x86_64-dell (after `make aros-dell`).
#
# Output in build/s17/app-TARGET: OpenCode, oclive and tasktest. Nothing in build/aros* or in the
# normal build changes: C is the default, and no release uses this.
# Checks: linking the C app with the same command gives the file the Makefile made (so the
# parser is the only difference), the Blood one holds bs_step and only one oc_sse_feed,
# aros-gates.sh, aros_lint (0 ERR) and reloc32.py.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
cd "$root"
T=${1:?usage: app.sh aros-x86_64|aros-x86_64-dell}
case $T in
aros-x86_64) O=build/aros ;;
aros-x86_64-dell) O=build/aros-dell; export AROS_SDKROOT=$root/build/sdk-dell ;;
*) echo "unknown target $T"; exit 1 ;;
esac
. ci/aros-env.sh
F=$HOME/Work/blood-aros/aros
D=build/s17/app-$T
[ -f "$O/libocore.a" ] || { echo "no $O/libocore.a: build the C app first"; exit 1; }
rm -rf "$D"; mkdir -p "$D"
var() { make -s --no-print-directory -f Makefile -f - print-var <<X
print-var: ; @echo \$($1)
X
}
INC="$(var ACFLAGS) -I$AROS_DEPS/include"
SRC="app/aros/opencode.c app/aros/transcript.c app/aros/diffview.c app/aros/cs.c $(var APP_SRC)"
LIBS="-L$O -locore -lcurl -lssl -L$AROS_DEPS/lib -ljansson -lcrypto -lz"
REF="-Doc_sse_init=ref_sse_init -Doc_sse_feed=ref_sse_feed -Doc_sse_reset=ref_sse_reset -Doc_sse_free=ref_sse_free"

# Blood's runtime, for this SDK, and the module
for f in core unsupported; do "$AROS_CC" $AROS_CFLAGS -c "$F/rt/$f.c" -o "$D/rt_$f.o"; done
(cd "$here" && AROS_SDKROOT=$AROS_SDKROOT "$F/bin/aros-blood" build --staticlib --emit-header "$root/$D/bs.h" -o "$root/$D/libbs.a")
"$AROS_CC" $AROS_CFLAGS $INC -I"$D" -c "$here/glue.c" -o "$D/glue.o"
"$AROS_CC" $AROS_CFLAGS $INC $REF -c ocore/src/oc_sse.c -o "$D/ref.o"
# glue.o and ref.o come before libocore.a, so its own oc_sse.o is never pulled in
BL="$D/glue.o $D/ref.o $D/libbs.a $D/rt_core.o $D/rt_unsupported.o"

app() { "$AROS_CC" $AROS_CFLAGS -Wno-pointer-sign $(var ACFLAGS) -Iapp -Iapp/aros -I"$AROS_DEPS/include" -DOC_UPDATE_TARGET="\"$T\"" \
        $SRC $1 $LIBS -liffparse -llocale $3 -o "$2"; }
app "" "$D/OpenCode.c-parser" ""
cmp "$D/OpenCode.c-parser" "$O/app/OpenCode" || { echo "FAIL: this link line does not make the Makefile's app"; exit 1; }
app "$BL" "$D/OpenCode" -lm
"$AROS_CC" $AROS_CFLAGS $INC tests/live/oclive.c $BL $LIBS -lm -o "$D/oclive"
"$AROS_CC" $AROS_CFLAGS $INC "$here/tasktest.c" $BL $LIBS -lm -o "$D/tasktest"

NM=$AROS_TOOLCHAIN/bin/llvm-nm
for f in OpenCode oclive tasktest; do
  "$NM" "$D/$f" | grep -q 'bs_step' || { echo "FAIL $f: no Blood parser"; exit 1; }
  [ "$("$NM" "$D/$f" | grep -c ' oc_sse_feed$')" = 1 ] || { echo "FAIL $f: oc_sse_feed"; exit 1; }
done
if "$NM" "$D/OpenCode.c-parser" | grep -q bs_step; then echo "FAIL: Blood in the C app"; exit 1; fi
ci/aros-gates.sh "$D/OpenCode" "$D/oclive" "$D/tasktest"
python3 -I "$HOME/.agents/skills/aros-architecture/aros_lint.py" "$D/OpenCode" "$D/oclive" "$D/tasktest"
for f in OpenCode oclive tasktest; do python3 -I "$F/tests/reloc32.py" "$D/$f"; done
ls -l "$D/OpenCode.c-parser" "$D/OpenCode"
echo "PASS app.sh $T"
