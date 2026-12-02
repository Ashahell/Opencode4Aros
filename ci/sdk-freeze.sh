#!/bin/sh
# Freeze the AROS ABI v1 SDK, host tools and clang toolchain into build/sdk as btrfs
# reflinks, so other projects rebuilding the shared Vulkan4Aros tree cannot pull
# them out from under this one (that happened on 2026-12-02 mid-Phase-0).
# Usage: ci/sdk-freeze.sh [CORE_TREE] [TOOLCHAIN]
set -eu
cd "$(dirname "$0")/.."
V1=/home/miller/Work/projects/Vulkan4Aros/src/abi/v1
CORE=${1:-$V1/core-pc-x86_64.pre-smp-20261202}
TC=${2:-$V1/toolchain-core-x86_64}
rm -rf build/sdk.new && mkdir -p build/sdk.new
cp -a --reflink=auto "$CORE/bin/pc-x86_64/AROS/Developer" build/sdk.new/Developer
cp -a --reflink=auto "$CORE/bin/linux-x86_64/tools" build/sdk.new/tools
cp -a --reflink=auto "$TC" build/sdk.new/toolchain
# host tool links that point into the shared tree -> the frozen toolchain's own binaries
for l in $(find build/sdk.new/tools -maxdepth 1 -type l -lname '/*'); do
  ln -sfn "../toolchain/bin/$(basename "$(readlink "$l")")" "$l"
done
{ echo "core=$CORE"; echo "toolchain=$TC"; date -u +frozen=%FT%TZ; } >build/sdk.new/SOURCE
rm -rf build/sdk && mv build/sdk.new build/sdk
cat build/sdk/SOURCE
