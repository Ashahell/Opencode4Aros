#!/bin/sh
# build.sh - spike s16: the Blood twin of app/oc_diff.c.
#
# Linux: build the Blood package (test, check, lint, static library), then build and run
#   G1 test_diff (unmodified, on glue.c + libbd.a)
#   G2 fuzz_diff + replay (unmodified) over tests/fuzz/corpus/diff
#   G5 the same two under ASan/UBSan
#   G3 difftest (C ref vs the Blood twin)
#   G8 bench
# AROS: build difftest and bench into build/s16/aros and run aros_lint (0 ERR) and
#   reloc32.py (0 range-limited relocations) on them (G7). They are not run here.
#
# Needs: ~/.blood/bin/blood, ~/Work/blood-aros/aros, $AROS_SDKROOT. BLOOD_JOBS=2.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
B=$root/build/s16
A=$HOME/Work/blood-aros/aros
BLOOD=$HOME/.blood/bin/blood
LINT=$HOME/.agents/skills/aros-architecture/aros_lint.py
export BLOOD_JOBS=2

mkdir -p "$B" "$B/aros"

# --- the Blood package: G6, then the Linux static library
cd "$here"
echo "== G6: blood test / check / lint =="
"$BLOOD" test
"$BLOOD" check
"$BLOOD" lint
"$BLOOD" build --staticlib --emit-header "$B/bd.h" -o "$B/libbd.a"

# --- the C reference under ref_diff_* names
cc -O2 -Wall -Wextra -Wno-unused-parameter -I"$root/app" \
   -Doc_diff_parse=ref_diff_parse -Doc_diff_text=ref_diff_text -Doc_diff_free=ref_diff_free \
   -c "$root/app/oc_diff.c" -o "$B/oc_diff_ref.o"

SAN="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
WARN="-Wall -Wextra -Wno-unused-parameter"

# --- G1: test_diff.c, unmodified, linked with glue.c and the Blood library
echo "== G1: test_diff on glue + libbd =="
cc -O2 $WARN -I"$root/app" -I"$root/tests/unit" -I"$B" \
   "$root/tests/unit/test_diff.c" "$here/glue.c" "$B/libbd.a" -lm -lpthread -ldl \
   -o "$B/test_diff_glue"
"$B/test_diff_glue"

# --- G2: fuzz_diff.c + replay.c, unmodified, over the committed corpus
echo "== G2: fuzz replay on glue + libbd =="
cc -O2 $WARN -I"$root/app" -I"$B" \
   "$root/tests/fuzz/fuzz_diff.c" "$root/tests/fuzz/replay.c" "$here/glue.c" "$B/libbd.a" \
   -lm -lpthread -ldl -o "$B/replay_diff_glue"
"$B/replay_diff_glue" diff "$root/tests/fuzz/corpus/diff"

# --- G5: the same two under ASan/UBSan
echo "== G5: test_diff and fuzz replay under ASan/UBSan =="
cc -O1 -g $SAN $WARN -I"$root/app" -I"$root/tests/unit" -I"$B" \
   "$root/tests/unit/test_diff.c" "$here/glue.c" "$B/libbd.a" -lm -lpthread -ldl \
   -o "$B/test_diff_san"
ASAN_OPTIONS=detect_leaks=1 "$B/test_diff_san"
cc -O1 -g $SAN $WARN -I"$root/app" -I"$B" \
   "$root/tests/fuzz/fuzz_diff.c" "$root/tests/fuzz/replay.c" "$here/glue.c" "$B/libbd.a" \
   -lm -lpthread -ldl -o "$B/replay_diff_san"
ASAN_OPTIONS=detect_leaks=1 "$B/replay_diff_san" diff "$root/tests/fuzz/corpus/diff"

# --- G3: difftest, every field of every row and pair against the C ref
echo "== G3: difftest =="
cc -O2 $WARN -I"$root/app" -I"$B" \
   "$here/difftest.c" "$here/glue.c" "$B/oc_diff_ref.o" "$B/libbd.a" -lm -lpthread -ldl \
   -o "$B/difftest"
"$B/difftest" "$root/tests/fuzz/corpus/diff"

# --- G8: bench
echo "== G8: bench =="
cc -O2 $WARN -I"$root/app" -I"$B" \
   "$here/bench.c" "$here/glue.c" "$B/oc_diff_ref.o" "$B/libbd.a" -lm -lpthread -ldl \
   -o "$B/bench"
"$B/bench"

# --- G7: the AROS difftest and bench, and both checks on them
echo "== G7: AROS difftest and bench =="
cd "$here"
"$A/bin/aros-blood" build --staticlib --emit-header "$B/aros/bd.h" -o "$B/aros/libbd.a"
"$A/bin/x86_64-unknown-aros-clang" -O2 $WARN -I"$root/app" \
   -Doc_diff_parse=ref_diff_parse -Doc_diff_text=ref_diff_text -Doc_diff_free=ref_diff_free \
   -c "$root/app/oc_diff.c" -o "$B/aros/oc_diff_ref.o"
for t in difftest bench; do
   "$A/bin/x86_64-unknown-aros-clang" -O2 $WARN -I"$root/app" -I"$B/aros" \
      "$here/$t.c" "$here/glue.c" "$B/aros/oc_diff_ref.o" "$B/aros/libbd.a" \
      -lblood_aros -lm -o "$B/aros/$t"
done
python3 -I "$LINT" "$B/aros/difftest" "$B/aros/bench"
python3 -I "$A/tests/reloc32.py" "$B/aros/difftest"
python3 -I "$A/tests/reloc32.py" "$B/aros/bench"
echo "build.sh: all Linux gates ran; the AROS binaries are built, not run (the owner runs them in the VM)"