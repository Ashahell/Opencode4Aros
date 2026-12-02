#!/bin/sh
# Build spikes/s02-net/ocprobe for AROS (pthread-free) into build/aros/ocprobe.
set -eu
cd "$(dirname "$0")/.."
. ci/aros-env.sh
mkdir -p build/aros
SRCS="spikes/s02-net/ocprobe.c ocore/gen/oc_types.c ocore/gen/oc_api.c ocore/src/oc_rt.c ocore/src/oc_aros_tls.c"
$AROS_CC $AROS_CFLAGS -g0 -D_XOPEN_SOURCE=600 -D__BSD_VISIBLE=1 -Wno-format-truncation \
  -Iocore/include -Iocore/gen -I$AROS_DEPS/include $SRCS \
  -L$AROS_DEPS/lib -lcurl -lssl -lcrypto -ljansson -lz -lmiami -lnet -o build/aros/ocprobe.dbg
$AROS_HOSTTOOLS/x86_64-pc-aros-strip --strip-unneeded -o build/aros/ocprobe build/aros/ocprobe.dbg
n=$($AROS_TOOLCHAIN/bin/llvm-nm build/aros/ocprobe.dbg | grep -c __pthread_Init_Func || true)
[ "$n" = 0 ] || { echo "libpthread linked in"; exit 1; }
ls -l build/aros/ocprobe
