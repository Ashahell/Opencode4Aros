#!/bin/sh
# build.sh - spike s17: the Blood twin of the parser in ocore/src/oc_sse.c.
#
# Linux: G6 the Blood package (test, check, lint, static library); then, once plain and once
# under ASan/UBSan with leak checks, on glue.c + libbs.a:
#   G1 test_sse.c (unmodified)   G2 fuzz_sse.c + replay.c (unmodified) over the corpus
#   G3 difftest (the C reference vs the Blood twin)
# G4 difftest must fail on a copy of the module with one rule broken. G8 bench.
# AROS: G7 build difftest and bench into build/s17/aros, aros_lint (0 ERR) and reloc32.py (0).
# They are not run here.
#
# Needs: ~/.blood/bin/blood, ~/Work/blood-aros/aros, $AROS_SDKROOT, jansson for AROS in
# the library folder that ci/aros-env.sh pairs with that SDK.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
B=$root/build/s17
A=$HOME/Work/blood-aros/aros
J=$(OC_ROOT=$root; . "$root/ci/aros-env.sh"; echo "$AROS_DEPS")
BLOOD=$HOME/.blood/bin/blood
LINT=$HOME/.agents/skills/aros-architecture/aros_lint.py
CORPUS=$root/tests/fuzz/corpus/sse
SEED=$root/tests/fuzz/seed/sse
export BLOOD_JOBS=2

WARN="-Wall -Wextra -Wno-unused-parameter"
INC="-I$root/ocore/include -I$root/tests/unit"
REF="-Doc_sse_init=ref_sse_init -Doc_sse_feed=ref_sse_feed -Doc_sse_reset=ref_sse_reset -Doc_sse_free=ref_sse_free"
LIBS="-ljansson -lm -lpthread -ldl"
mkdir -p "$B/aros" "$B/g4"

cd "$here"
echo "== G6: blood test / check / lint =="
"$BLOOD" test
"$BLOOD" check
"$BLOOD" lint
"$BLOOD" build --staticlib --emit-header "$B/bs.h" -o "$B/libbs.a"

# gates TAG CFLAGS...: G1, G2 and G3 built with these flags, the C reference included
gates() {
   t=$1; shift
   cc "$@" $WARN $INC $REF -c "$root/ocore/src/oc_sse.c" -o "$B/ref_$t.o"
   cc "$@" $WARN $INC -I"$B" "$root/tests/unit/test_sse.c" "$root/ocore/src/oc_store.c" \
      "$here/glue.c" "$B/ref_$t.o" "$B/libbs.a" $LIBS -o "$B/test_sse_$t"
   cc "$@" $WARN $INC -I"$B" "$root/tests/fuzz/fuzz_sse.c" "$root/tests/fuzz/replay.c" \
      "$here/glue.c" "$B/ref_$t.o" "$B/libbs.a" $LIBS -o "$B/replay_sse_$t"
   cc "$@" $WARN $INC -I"$B" "$here/difftest.c" "$here/glue.c" "$B/ref_$t.o" "$B/libbs.a" \
      $LIBS -o "$B/difftest_$t"
   echo "== G1 ($t): test_sse =="
   "$B/test_sse_$t" "$root/tests/fixtures/server-v2.json"
   echo "== G2 ($t): fuzz replay =="
   "$B/replay_sse_$t" sse "$CORPUS"
   echo "== G3 ($t): difftest =="
   "$B/difftest_$t" "$CORPUS" "$SEED"
}
gates plain -O2
export ASAN_OPTIONS=detect_leaks=1
gates san -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined

echo "== G4: difftest must fail when retry accepts bytes above '9' =="
cp package.blood "$B/g4/"
sed "s/if c < '0' || c > '9' { break }/if c < '0' { break }/" bs.blood > "$B/g4/bs.blood"
if cmp -s bs.blood "$B/g4/bs.blood"; then echo "G4: the rule to break was not found"; exit 1; fi
(cd "$B/g4" && "$BLOOD" build --staticlib --emit-header "$B/g4/bs.h" -o "$B/g4/libbs.a")
cc -O2 $WARN $INC -I"$B/g4" difftest.c glue.c "$B/ref_plain.o" "$B/g4/libbs.a" $LIBS -o "$B/g4/difftest"
if "$B/g4/difftest" "$CORPUS" "$SEED" > "$B/g4/out.txt"; then echo "G4: difftest did not fail"; exit 1; fi
grep 'difference(s)' "$B/g4/out.txt"

echo "== G8: bench =="
cc -O2 $WARN $INC -I"$B" bench.c glue.c "$B/ref_plain.o" "$B/libbs.a" $LIBS -o "$B/bench"
"$B/bench"

echo "== G7: AROS difftest and bench =="
CC=$A/bin/x86_64-unknown-aros-clang
"$A/bin/aros-blood" build --staticlib --emit-header "$B/aros/bs.h" -o "$B/aros/libbs.a"
"$CC" -O2 $WARN $INC -I"$J/include" $REF -c "$root/ocore/src/oc_sse.c" -o "$B/aros/ref.o"
for t in difftest bench; do
   "$CC" -O2 $WARN $INC -I"$J/include" -I"$B/aros" "$t.c" glue.c "$B/aros/ref.o" \
      "$B/aros/libbs.a" "$J/lib/libjansson.a" -lblood_aros -lm -o "$B/aros/$t"
done
python3 -I "$LINT" "$B/aros/difftest" "$B/aros/bench"
python3 -I "$A/tests/reloc32.py" "$B/aros/difftest"
python3 -I "$A/tests/reloc32.py" "$B/aros/bench"
echo "build.sh: all Linux gates passed; the AROS programs are built, not run"
