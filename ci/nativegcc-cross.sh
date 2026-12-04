#!/bin/sh
# Stage 1 of the native AROS gcc: build x86_64-aros cross binutils 2.47 and gcc 16.2.0
# (C, C++, libgcc, libstdc++) on Linux, from GNU sources patched with AROS's own
# tools/crosstools/gnu diffs, against the frozen ABI v1 SDK (build/sdk/Developer).
# Sources: build/nativegcc/src (fetched by hand, GNU signatures checked).
# Result: build/nativegcc/cross. Log: build/nativegcc/cross-<step>.log
#   ci/nativegcc-cross.sh [binutils|gcc|libs|all]
set -eu
cd "$(dirname "$0")/.."
ROOT=$PWD
N=$ROOT/build/nativegcc
SRC=$N/src
SYSROOT=${SYSROOT:-$ROOT/build/sdk/Developer}
PREFIX=$N/cross
J=$(nproc)
export PATH=$PREFIX/bin:$PATH
step=${1:-all}

if [ "$step" = binutils ] || [ "$step" = all ]; then
  rm -rf "$N/b-binutils" && mkdir -p "$N/b-binutils" && cd "$N/b-binutils"
  "$SRC/binutils-2.47/configure" --target=x86_64-aros --prefix="$PREFIX" \
    --with-sysroot="$SYSROOT" --disable-werror --disable-nls --disable-gdb \
    --disable-gprofng --enable-separate-code=no >"$N/cross-binutils.log" 2>&1
  make -j"$J" >>"$N/cross-binutils.log" 2>&1
  make install >>"$N/cross-binutils.log" 2>&1
  cd "$ROOT"
fi

if [ "$step" = gcc ] || [ "$step" = all ]; then
  rm -rf "$N/b-gcc" && mkdir -p "$N/b-gcc" && cd "$N/b-gcc"
  "$SRC/gcc-16.2.0/configure" --target=x86_64-aros --prefix="$PREFIX" \
    --with-sysroot="$SYSROOT" --with-native-system-header-dir=/include \
    --enable-languages=c,c++ --disable-multilib --disable-nls --disable-bootstrap \
    --disable-libssp --disable-libstdcxx-pch --disable-libunwind-exceptions \
    --disable-sjlj-exceptions --disable-tls --disable-plugin --disable-shared \
    --disable-lto --disable-libquadmath --disable-libgomp --disable-libatomic \
    --disable-libsanitizer --disable-libvtv --disable-libitm \
    --enable-version-specific-runtime-libs --with-dwarf2 --enable-long-long \
    >"$N/cross-gcc.log" 2>&1
  make -j"$J" all-gcc >>"$N/cross-gcc.log" 2>&1
  make install-gcc >>"$N/cross-gcc.log" 2>&1
  cd "$ROOT"
fi

if [ "$step" = libs ] || [ "$step" = all ]; then
  cd "$N/b-gcc"; TF="-O2 -g0 -mcmodel=large -mno-red-zone"
  make -j"$J" all-target-libgcc CFLAGS_FOR_TARGET="$TF" >"$N/cross-libs.log" 2>&1
  make install-target-libgcc >>"$N/cross-libs.log" 2>&1
  make -j"$J" all-target-libstdc++-v3 CFLAGS_FOR_TARGET="$TF" CXXFLAGS_FOR_TARGET="$TF" >>"$N/cross-libs.log" 2>&1
  make install-target-libstdc++-v3 >>"$N/cross-libs.log" 2>&1
  cd "$ROOT"
fi
echo "PASS nativegcc-cross $step"
