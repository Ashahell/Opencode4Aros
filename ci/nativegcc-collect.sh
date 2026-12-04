#!/bin/sh
# collect-aros (AROS's link step, called by gcc) built from the ABI v1 AROS source.
#   host:   build/nativegcc/cross/x86_64-aros/bin/collect-aros, running stage-1 cross binutils
#   native: build/nativegcc/native-<sdk>/Developer/libexec/gcc/x86_64-aros/16.2.0/collect2,
#           an AROS program calling Developer:bin/ld, nm, objdump, strip
#   ci/nativegcc-collect.sh [SDK]     SDK: build/sdk (default) or build/sdk-dell
set -eu
cd "$(dirname "$0")/.."
ROOT=$PWD
N=$ROOT/build/nativegcc
CA=${COLLECT_SRC:-$HOME/Work/projects/Vulkan4Aros/src/abi/v1/AROS/tools/collect-aros}
SDK=${1:-build/sdk}
TAG=$(basename "$SDK")
SYSROOT=$ROOT/$SDK/Developer
X=$N/cross/bin/x86_64-aros
# a private copy of the source with our AROS fixes (ci/patches/collect-aros-*.patch)
SRC=$N/collect/src
mkdir -p "$SRC/tools/collect-aros"
cp "$CA"/*.c "$CA"/*.h "$CA"/env.h.in "$SRC/tools/collect-aros/"
for p in "$ROOT"/ci/patches/collect-aros-*.patch; do (cd "$SRC" && patch -s -p1 <"$p"); done
CA=$SRC/tools/collect-aros
FILES="collect-aros.c gensets.c misc.c backend-generic.c docommand-exec.c"
envh() {  # $1 dir, $2 ld, $3 strip, $4 nm, $5 objdump
  mkdir -p "$1"
  cat >"$1/env.h" <<EOT
#ifndef _ENV_H_
#define _ENV_H_
#define LD_NAME      "$2"
#define STRIP_NAME   "$3"
#define NM_NAME      "$4"
#define OBJDUMP_NAME "$5"
#define TARGET_CPU_x86_64
#define OBJECT_FORMAT "-melf_x86_64"
#endif
EOT
}
# host
H=$N/collect/host
envh "$H" "$X-ld" "$X-strip" "$X-nm" "$X-objdump"
(cd "$CA" && gcc -O2 -Wall -o "$H/collect-aros" -I "$H" -I . -DOBJLIBDIR=\"$ROOT/build/sdk/Developer/lib\" $FILES)
ln -sfn "$H/collect-aros" "$N/cross/x86_64-aros/bin/collect-aros"
# native
A=$N/collect/native-$TAG
envh "$A" "Developer:bin/ld" "Developer:bin/strip" "Developer:bin/nm" "Developer:bin/objdump"
D=$N/native-$TAG/Developer/libexec/gcc/x86_64-aros/16.2.0
mkdir -p "$D"
(cd "$CA" && "$X-gcc" --sysroot="$SYSROOT" -O2 -mcmodel=large -mno-red-zone -o "$D/collect2" \
   -I "$A" -I . -DOBJLIBDIR=\"Developer:lib\" $FILES -L"$N/shim/$TAG" -Wl,-u,pthread_once -locpthread)
echo "PASS nativegcc-collect $TAG"
