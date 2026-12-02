#!/bin/sh
# Cross-build the AROS-contrib C dependencies of ocore-c (jansson, OpenSSL, curl)
# outside the AROS tree, using the contrib AROS patches. Output: $AROS_DEPS.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/aros-env.sh"
SRC=$HERE/../build/src
WORK=$HERE/../build/deps/work
mkdir -p "$WORK" "$AROS_DEPS"
J=${JOBS:-8}
export AR="$AROS_TOOLCHAIN/bin/llvm-ar" RANLIB="$AROS_TOOLCHAIN/bin/llvm-ranlib" NM="$AROS_TOOLCHAIN/bin/llvm-nm"
export AROS_RANLIB="$RANLIB"
CPPDEFS="-D_XOPEN_SOURCE=600 -D__BSD_VISIBLE=1"

step() { echo "=== $*"; }

build_jansson() {
  step jansson
  rm -rf "$WORK/jansson" && mkdir -p "$WORK/jansson" && tar -xzf "$SRC/jansson-2.14.1.tar.gz" -C "$WORK/jansson" --strip-components=1
  cd "$WORK/jansson"
  CC="$AROS_CC" CFLAGS="$AROS_CFLAGS $CPPDEFS" ./configure --host=x86_64-aros --prefix="$AROS_DEPS" \
     --disable-shared --enable-static >config.out 2>&1 || { tail -30 config.log; exit 1; }
  make -j"$J" -C src >make.out 2>&1 || { tail -30 make.out; exit 1; }
  make -C src install >/dev/null && make install-data-am >/dev/null 2>&1 || true
  cp src/jansson.h src/jansson_config.h "$AROS_DEPS/include/" 2>/dev/null || true
}

build_openssl() {
  step openssl
  rm -rf "$WORK/openssl" && mkdir -p "$WORK/openssl" && tar -xzf "$SRC/openssl-4.0.1.tar.gz" -C "$WORK/openssl" --strip-components=1
  cd "$WORK/openssl" && patch -p1 -s <"$SRC/openssl-4.0.1-aros.diff"
  export AROS_CFLAGS="$AROS_CFLAGS"
  ./Configure aros-x86_64-buildsys no-threads no-ssl3 no-asm no-shared no-tests no-apps no-docs \
     --prefix="$AROS_DEPS" --openssldir=/ENVARC/SSL >config.out 2>&1 || { tail -30 config.out; exit 1; }
  make -j"$J" build_libs >make.out 2>&1 || { grep -m20 -E "error|Error" make.out; tail -20 make.out; exit 1; }
  make install_dev >/dev/null
}

build_curl() {
  step curl
  rm -rf "$WORK/curl" && mkdir -p "$WORK/curl" && tar -xJf "$SRC/curl-8.21.0.tar.xz" -C "$WORK/curl" --strip-components=1
  cd "$WORK/curl" && patch -p1 -s <"$SRC/curl-8.21.0-aros.diff"
  # Non-blocking stays as contrib has it (IoctlSocket FIONBIO): blocking sockets
  # stop curl's timers (CURLOPT_TIMEOUT never fires, recv never returns EAGAIN).
  # AROSTCP rejects setsockopt(SO_NOSIGPIPE) (ENOPROTOOPT) -> every socket_open
  # fails; bsdsocket has no SIGPIPE anyway.
  sed -i 's|^#ifdef SO_NOSIGPIPE$|#if defined(SO_NOSIGPIPE) \&\& !defined(__AROS__)|' lib/curl_setup.h
  grep -q "SO_NOSIGPIPE) && !defined(__AROS__)" lib/curl_setup.h
  CC="$AROS_CC" CFLAGS="$AROS_CFLAGS" CPPFLAGS="$CPPDEFS -I$AROS_DEPS/include" LDFLAGS="-L$AROS_DEPS/lib -L$AROS_DEPS/lib64" \
  LIBS="-lmiami -lnet" ./configure --host=x86_64-aros --prefix="$AROS_DEPS" \
     --disable-shared --enable-static --without-libpsl --disable-ipv6 --disable-socketpair \
     --with-openssl="$AROS_DEPS" --without-brotli --without-zstd --without-libidn2 --without-nghttp2 \
     --disable-ldap --disable-rtsp --disable-dict --disable-telnet --disable-tftp --disable-pop3 \
     --disable-imap --disable-smtp --disable-gopher --disable-mqtt --disable-smb --disable-docs \
     --disable-manual --enable-websockets --disable-threaded-resolver --disable-threadsafe >config.out 2>&1 || { tail -40 config.log; exit 1; }
  make -j"$J" -C lib >make.out 2>&1 || { grep -m20 -E "error" make.out; tail -20 make.out; exit 1; }
  make -C lib install >/dev/null && make -C include install >/dev/null
  grep -E "^#define (USE_WEBSOCKETS|USE_OPENSSL|HAVE_IOCTLSOCKET_CAMEL_FIONBIO)" lib/curl_config.h || true
}

for t in ${*:-jansson openssl curl}; do "build_$t"; done
ls -la "$AROS_DEPS/lib"* 2>/dev/null
