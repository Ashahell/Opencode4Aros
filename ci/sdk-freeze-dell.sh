#!/bin/sh
# Freeze the SDK that matches the Dell E6320's AROS (pc-x86_64 SMP from master, no
# tc_SpinLock in struct Task) into build/sdk-dell. Toolchain and host tools are shared
# with build/sdk (same clang 20). Binaries for the Dell must be built against this SDK:
# our ABI v1 SDK puts every struct Process field after pr_Task 128 bytes further on,
# which crashes the C startup (__startup_fromwb) and anything that reads pr_* fields.
# Usage: ci/sdk-freeze-dell.sh [DEVELOPER_DIR]
set -eu
cd "$(dirname "$0")/.."
DEV=${1:-$HOME/Work/lanes/e1000-smp-port-lock-v2/build/bin/pc-x86_64-smp/AROS/Developer}
rm -rf build/sdk-dell.new && mkdir -p build/sdk-dell.new
cp -a --reflink=auto "$DEV" build/sdk-dell.new/Developer
ln -s ../sdk/toolchain build/sdk-dell.new/toolchain
ln -s ../sdk/tools build/sdk-dell.new/tools
{ echo "developer=$DEV"; echo "toolchain=../sdk (shared)"; date -u +frozen=%FT%TZ; } >build/sdk-dell.new/SOURCE
rm -rf build/sdk-dell && mv build/sdk-dell.new build/sdk-dell
cat build/sdk-dell/SOURCE
