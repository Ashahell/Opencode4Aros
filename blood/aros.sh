#!/bin/sh
# aros.sh TARGET - link the AROS app, oclive and the lock tests with both Blood modules (the diff,
# blood/bd.blood, and the event-stream parser, blood/bs.blood) in place of the C ones, after
# `make aros`. TARGET: aros-x86_64 or aros-x86_64-dell.
#
# Output in build/blood/TARGET: OpenCode, OpenCode.c-parser, oclive, locktest,
# locktest-nolock (no lock: it must fail, and may crash, so only in a VM), the Blood
# library and its own header (the two targets' headers differ), the glue objects and the Blood
# runtime. Nothing in build/aros* changes: C is the default, and no release uses this.
#
# Checks, as in spikes/s17-blood-sse/app.sh: this link line without the Blood parts makes the
# Makefile's app byte for byte; in every program bd_parse and bs_step are present and each of
# oc_diff_parse/text/free and oc_sse_init/feed/reset/free is defined exactly once; then
# ci/aros-gates.sh, aros_lint (0 ERR) and reloc32.py. The programs are built, not run here.
#
# AROS_SDKROOT and AROS_DEPS: ci/aros-env.sh keeps values already set, so the Dell lane passes
# its own (G8); the pattern script's default (build/sdk-dell) applies only when nothing is set.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
cd "$root"
T=${1:?usage: aros.sh aros-x86_64|aros-x86_64-dell}
case $T in
aros-x86_64) O=build/aros ;;
aros-x86_64-dell) O=build/aros-dell; export AROS_SDKROOT=${AROS_SDKROOT:-$root/build/sdk-dell} ;;
*) echo "unknown target $T"; exit 1 ;;
esac
. ci/aros-env.sh
F=$HOME/Work/blood-aros/aros
D=build/blood/$T
[ -f "$O/libocore.a" ] || { echo "no $O/libocore.a: run 'make aros' first"; exit 1; }
[ -f "$O/app/OpenCode" ] || { echo "no $O/app/OpenCode: run 'make aros' first"; exit 1; }
rm -rf "$D"; mkdir -p "$D"
var() { make -s --no-print-directory -f Makefile -f - print-var <<X
print-var: ; @echo \$($1)
X
}
INC="$(var ACFLAGS) -I$AROS_DEPS/include"
SRC="app/aros/opencode.c app/aros/transcript.c app/aros/diffview.c app/aros/cs.c $(var APP_SRC)"
LIBS="-L$O -locore -lcurl -lssl -L$AROS_DEPS/lib -ljansson -lcrypto -lz"
REF="-Doc_sse_init=ref_sse_init -Doc_sse_feed=ref_sse_feed -Doc_sse_reset=ref_sse_reset -Doc_sse_free=ref_sse_free"

# Blood's runtime for this SDK, and the library (one Blood build at a time, BLOOD_JOBS=2)
for f in core unsupported; do "$AROS_CC" $AROS_CFLAGS -c "$F/rt/$f.c" -o "$D/rt_$f.o"; done
(cd blood && AROS_SDKROOT=$AROS_SDKROOT BLOOD_JOBS=2 "$F/bin/aros-blood" build --staticlib --emit-header "$root/$D/ocb.h" -o "$root/$D/libocb.a")
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iapp -Iocore/include -I"$D" -c blood/glue_diff.c -o "$D/glue_diff.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -Iocore/include -I"$AROS_DEPS/include" -I"$D" -c blood/glue_sse.c -o "$D/glue_sse.o"
"$AROS_CC" $AROS_CFLAGS -Wall -Wextra -c blood/ocb_lock.c -o "$D/ocb_lock.o"
"$AROS_CC" $AROS_CFLAGS $INC $REF -c ocore/src/oc_sse.c -o "$D/ref.o"
# glue and ref come before libocore.a, so its own oc_sse.o is never pulled in; -DOC_BLOOD
# empties app/oc_diff.c in the app, so glue_diff.o is the only oc_diff_* there
BL="$D/glue_diff.o $D/glue_sse.o $D/ref.o $D/ocb_lock.o $D/libocb.a $D/rt_core.o $D/rt_unsupported.o"

app() { "$AROS_CC" $AROS_CFLAGS -Wno-pointer-sign $(var ACFLAGS) -Iapp -Iapp/aros -I"$AROS_DEPS/include" -DOC_UPDATE_TARGET="\"$T\"" \
        $SRC $1 $LIBS -liffparse -llocale $3 -o "$2"; }
app "" "$D/OpenCode.c-parser" ""
cmp "$D/OpenCode.c-parser" "$O/app/OpenCode" || { echo "FAIL: this link line does not make the Makefile's app"; exit 1; }
app "-DOC_BLOOD $BL" "$D/OpenCode" -lm
"$AROS_CC" $AROS_CFLAGS $INC tests/live/oclive.c $BL $LIBS -lm -o "$D/oclive"
# the test programs get a lock that counts the tasks inside Blood; the app's does not
for v in locktest locktest-nolock; do
  X=-DOCB_TEST; [ $v = locktest ] || X="$X -DOCB_NO_LOCK"
  "$AROS_CC" $AROS_CFLAGS -Wall -Wextra $X -c blood/ocb_lock.c -o "$D/ocb_lock-$v.o"
  "$AROS_CC" $AROS_CFLAGS $INC $X -Iapp -Iblood blood/locktest.c $(echo "$BL" | sed "s#/ocb_lock\.o#/ocb_lock-$v.o#") $LIBS -lm -o "$D/$v"
done

NM=$AROS_TOOLCHAIN/bin/llvm-nm
for f in OpenCode oclive locktest locktest-nolock; do
  "$NM" "$D/$f" | grep -q ' bd_parse$' || { echo "FAIL $f: no bd_parse"; exit 1; }
  "$NM" "$D/$f" | grep -q ' bs_step$' || { echo "FAIL $f: no bs_step"; exit 1; }
  for sym in oc_diff_parse oc_diff_text oc_diff_free oc_sse_init oc_sse_feed oc_sse_reset oc_sse_free; do
    [ "$("$NM" "$D/$f" | grep -c " $sym\$")" = 1 ] || { echo "FAIL $f: $sym not defined exactly once"; exit 1; }
  done
done
if "$NM" "$D/OpenCode.c-parser" | grep -qE ' (bd_parse|bs_step)$'; then echo "FAIL: Blood in the C-parser app"; exit 1; fi
if "$NM" "$D/OpenCode" | grep -q ' ocb_max_inside$'; then echo "FAIL: the app has the test lock"; exit 1; fi
ci/aros-gates.sh "$D/OpenCode" "$D/oclive" "$D/locktest" "$D/locktest-nolock"
python3 -I "$HOME/.agents/skills/aros-architecture/aros_lint.py" "$D/OpenCode" "$D/oclive" "$D/locktest" "$D/locktest-nolock"
for f in OpenCode oclive locktest locktest-nolock; do python3 -I "$F/tests/reloc32.py" "$D/$f"; done
ls -l "$D/OpenCode.c-parser" "$D/OpenCode"
echo "PASS aros.sh $T"
