#!/bin/sh
# Stage 2 of the native AROS gcc: Canadian cross (build=linux, host=target=x86_64-aros)
# of binutils 2.47 and gcc 16.2.0 with the stage-1 cross tools (ci/nativegcc-cross.sh).
# gmp, mpfr and mpc build in-tree (AROS portssources, gmp with AROS's diff).
#   ci/nativegcc-native.sh [binutils|gcc|all] [SDK]   SDK: build/sdk (QEMU, default) or build/sdk-dell
# Result: build/nativegcc/native-<sdk>/Developer (staged with DESTDIR). Logs beside it.
set -eu
cd "$(dirname "$0")/.."
ROOT=$PWD
N=$ROOT/build/nativegcc
SRC=$N/src
SDK=${2:-build/sdk}
TAG=$(basename "$SDK")
SYSROOT=$ROOT/$SDK/Developer
OUT=$N/native-$TAG
J=$(nproc)
export PATH=$N/cross/bin:$PATH
# Code AROS can load anywhere and run on a shared interrupt stack.
TFLAGS="-O2 -mcmodel=large -mno-red-zone"
export CC_FOR_BUILD=gcc CXX_FOR_BUILD=g++
export CC="x86_64-aros-gcc --sysroot=$SYSROOT" CXX="x86_64-aros-g++ --sysroot=$SYSROOT"
export CFLAGS="$TFLAGS" CXXFLAGS="$TFLAGS"
# emulated TLS calls pthread; the SDK's libpthread faults before main on the guest (see the shim)
mkdir -p "$N/shim"
# (an archive pulled in with -u: libtool will not take a bare object into its libraries)
mkdir -p "$N/shim/$TAG"
x86_64-aros-gcc --sysroot="$SYSROOT" $TFLAGS -w -c "$ROOT/ci/nativegcc-pthread.c" -o "$N/shim/$TAG/pthread.o"
rm -f "$N/shim/$TAG/libocpthread.a" && x86_64-aros-ar rcs "$N/shim/$TAG/libocpthread.a" "$N/shim/$TAG/pthread.o"
export LDFLAGS="-L$N/shim/$TAG -Wl,-u,pthread_once -locpthread" LDFLAGS_FOR_BUILD="-O2"
export AR=x86_64-aros-ar RANLIB=x86_64-aros-ranlib NM=x86_64-aros-nm STRIP=x86_64-aros-strip
step=${1:-all}

# The prefix as AROS sees it: Developer: is assigned to the folder holding bin/, lib/, libexec/.
PFX=/Developer

if [ "$step" = binutils ] || [ "$step" = all ]; then
  B=$N/n-binutils-$TAG
  rm -rf "$B" && mkdir -p "$B" && cd "$B"
  "$SRC/binutils-2.47/configure" --build=x86_64-pc-linux-gnu --host=x86_64-aros --target=x86_64-aros \
    --prefix=$PFX --with-sysroot=SYS:Developer --disable-werror --disable-nls --disable-gdb \
    --disable-gprofng --disable-plugins --disable-shared --enable-separate-code=no \
    >"$N/native-$TAG-binutils.log" 2>&1
  make -j"$J" >>"$N/native-$TAG-binutils.log" 2>&1
  make install DESTDIR="$OUT" >>"$N/native-$TAG-binutils.log" 2>&1
  cd "$ROOT"
fi

if [ "$step" = gcc ] || [ "$step" = all ]; then
  B=$N/n-gcc-$TAG
  rm -rf "$B" && mkdir -p "$B" && cd "$B"
  "$SRC/gcc-16.2.0/configure" --build=x86_64-pc-linux-gnu --host=x86_64-aros --target=x86_64-aros \
    --prefix=$PFX --with-sysroot=/Developer --with-build-sysroot="$SYSROOT" \
    --with-native-system-header-dir=/include \
    --enable-languages=c --disable-multilib --disable-nls --disable-bootstrap \
    --disable-libssp --disable-libunwind-exceptions --disable-sjlj-exceptions --disable-tls \
    --disable-plugin --disable-shared --disable-lto --without-isl --without-zstd \
    --disable-libquadmath --disable-libgomp --disable-libatomic --disable-libsanitizer \
    --disable-libvtv --disable-libitm --disable-libstdcxx \
    --enable-version-specific-runtime-libs --with-dwarf2 --enable-long-long \
    >"$N/native-$TAG-gcc.log" 2>&1
  make -j"$J" all-gcc >>"$N/native-$TAG-gcc.log" 2>&1
  make install-gcc DESTDIR="$OUT" >>"$N/native-$TAG-gcc.log" 2>&1
  cd "$ROOT"
fi
echo "PASS nativegcc-native $step $TAG"
