# Source me. AROS x86_64 (ABI v1, clang 20) cross toolchain + SDK, frozen inside
# this project by ci/sdk-freeze.sh (never point at the shared Vulkan4Aros tree:
# other projects rebuild it in place).
# Run from the repository root (the Makefile does). Inside the toolchain container
# (ci/Dockerfile) AROS_SDKROOT and AROS_DEPS point at /opt/oc-aros instead.
OC_ROOT=${OC_ROOT:-$PWD}
export AROS_SDKROOT=${AROS_SDKROOT:-$OC_ROOT/build/sdk}
export AROS_TOOLCHAIN=$AROS_SDKROOT/toolchain
export AROS_SDK=$AROS_SDKROOT/Developer
export AROS_HOSTTOOLS=$AROS_SDKROOT/tools
export AROS_CC=$OC_ROOT/ci/x86_64-aros-cc
export AROS_CFLAGS="-O2 -Wall -fno-stack-protector -fno-strict-aliasing"
# Cross-built curl/openssl/jansson (ci/build-deps.sh), one set per SDK: a set only links with the
# AROS version it was built for.
case ${AROS_SDKROOT%/} in *sdk-dell) deps=aros-dell ;; *) deps=aros ;; esac
export AROS_DEPS=${AROS_DEPS:-$OC_ROOT/build/deps/$deps}
