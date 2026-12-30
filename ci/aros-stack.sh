#!/bin/bash
# aros-stack.sh - do our AROS programs fit in the stacks they get?
#
#   ci/aros-stack.sh
#
# Takes:   nothing. The AROS program sources as `make aros` lists them, the AROS cross gcc of
#          the sibling Vulkan4AROS checkout (VK_ROOT overrides where), and the shared
#          aros_stack.py.
# Does:    compiles every file with gcc -fcallgraph-info=su into a temp dir, keeps nothing and
#          links nothing, then adds up the call chains per program.
# Returns: 0 all fit, 1 one does not, 2 no toolchain or a file did not compile.
#
# Why gcc, when the release is built with clang: only gcc writes the call graph. The frames of
# the two differ a little, so read the numbers as an estimate; the 8 KB reserve absorbs some.
# jansson, OpenSSL and curl headers come from AROS_DEPS, or from this host when that is not
# built; what those libraries use themselves is not seen.
# AROS has no mkdtemp, which test_app uses on the host: mktemp stands in, as nothing is run.
#
# The stacks: OpenCode and OCUpdate ask for theirs in dist/aros/icons/*.info.src; a program
# started from a Shell, live tests included, gets AROS's default, 40960. Tasks: NP_StackSize in oc_sys.c and oc_mproc.c.
set -u
cd "$(dirname "$0")/.." || exit 2
VK=${VK_ROOT:-$PWD/../projects/Vulkan4Aros}
TOOL=$HOME/.agents/skills/aros-architecture/aros_stack.py
[ -f "$VK/scripts/aros_build_env.sh" ] || { echo "aros-stack: no Vulkan4AROS checkout at $VK (set VK_ROOT)" >&2; exit 2; }
[ -f "$TOOL" ] || { echo "aros-stack: $TOOL missing (run Vulkan4AROS tools/archguard/install.sh)" >&2; exit 2; }
O=$(mktemp -d) || exit 2
trap 'rm -rf "$O"' EXIT
CC=$(AROS_ABI=v1; . "$VK/scripts/aros_build_env.sh" > /dev/null; for g in "$AROS_TOOLCHAIN"/{,bin/}x86_64-aros-gcc; do [ -x "$g" ] && echo "$g $AROS_SDK_INCLUDE" && break; done)
SDK=${CC#* } CC=${CC%% *}
[ -x "$CC" ] || { echo "aros-stack: no cross gcc in the Vulkan4AROS toolchain" >&2; exit 2; }
DEPS=${AROS_DEPS:-$PWD/build/deps/aros}/include
if [ ! -f "$DEPS/jansson.h" ]; then
    DEPS=$O/inc; mkdir "$DEPS"
    ln -s /usr/include/{jansson.h,jansson_config.h,openssl,curl} "$DEPS/"
fi
mkdir "$O/strings" && python3 tools/catcomp.py header app/aros/catalogs/OpenCode.cd "$O/strings/strings.h" > /dev/null || exit 2
export CC SDK DEPS O
one() {
    local n; n=$(printf %s "$1" | tr / _)
    "$CC" -O2 -mcmodel=large -mno-red-zone -fno-stack-protector -fno-strict-aliasing -w \
        -D_XOPEN_SOURCE=600 -D__BSD_VISIBLE=1 -DOC_UPDATE_TARGET='"x"' -Dmkdtemp=mktemp -Iocore/include -Iocore/gen -Iapp -Iapp/aros -Itests/unit \
        -Ih2 -I"$O/strings" -I"$SDK" -I"$SDK/aros/posixc" -I"$SDK/aros/stdc" -I"$DEPS" -fcallgraph-info=su \
        -c "$1" -o "$O/$n.o" 2> "$O/$n.err" || { echo "aros-stack: $1 did not compile:" >&2; grep -m3 error "$O/$n.err" >&2; return 1; }
}
export -f one
var() { make -s --no-print-directory -f Makefile -f - print-var <<< "print-var: ; @echo \$($1)"; }
lib=$(var LIBOCORE_SRC); app=$(var APP_SRC)
view="app/aros/opencode.c app/aros/transcript.c app/aros/diffview.c app/aros/cs.c"
live="tests/live/test_app.c tests/live/oclive.c tests/live/ocstress.c"
[ -n "$lib" ] && [ -n "$app" ] || { echo "aros-stack: no file lists in the Makefile" >&2; exit 2; }
printf '%s\n' $lib $app $view app/ocupdate.c worker/ocworker.c $live | sort -u | xargs -P 6 -I{} bash -c 'one {}' || exit 2

TASK=$(sed -n 's/.*NP_StackSize, *\([0-9]*\),.*/\1/p' ocore/src/oc_sys.c)
RUNNER=$(sed -n 's/.*NP_StackSize, *\([0-9]*\), NP_UserData.*/\1/p' ocore/src/oc_mproc.c)
case "$TASK-$RUNNER" in *[!0-9-]*|-*|*-) echo "aros-stack: task stack sizes not found in oc_sys.c and oc_mproc.c" >&2; exit 2;; esac
icon() { sed -n 's/^STACK *= *//p' "dist/aros/icons/$1.info.src"; }
rc=0
prog() { # prog NAME MAIN_STACK FILE...
    local name=$1 limit=$2 d=$O/$1 f r; shift 2; mkdir "$d"
    for f in "$@"; do ln "$O/$(printf %s "$f" | tr / _).ci" "$d/"; done
    echo "== $name"
    python3 -I "$TOOL" "$d" --limit "$limit" --root "task_entry=$TASK" --root "runner=$RUNNER" | cut -c1-400; r=${PIPESTATUS[0]}
    [ "$r" = 0 ] || rc=1
}
prog OpenCode "$(icon OpenCode)" $lib $app $view
prog OCUpdate "$(icon OCUpdate)" $lib app/ocupdate.c
prog ocworker 40960 $lib worker/ocworker.c
# The live tests run on AROS too. An overflow there does not fail the test, it corrupts the machine:
# test_app's main() had 194856 bytes of arrays and hung the Dell twice (2026-12-29 and 30).
prog test_app 40960 $lib $app tests/live/test_app.c
prog oclive 40960 $lib tests/live/oclive.c
prog ocstress 40960 $lib tests/live/ocstress.c
exit $rc
