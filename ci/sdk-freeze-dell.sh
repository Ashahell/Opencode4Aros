#!/bin/sh
# Freeze the SDK that matches the Dell E6320's AROS (the system build the Dell runs, from
# master: no tc_SpinLock in struct Task) into build/sdk-dell. Binaries for the Dell must be
# built against this SDK: the other one puts every struct Process field after pr_Task 128
# bytes further on, which crashes the C startup (__startup_fromwb) and anything that reads
# pr_* fields.
# Usage: ci/sdk-freeze-dell.sh [CORE_TREE] [TOOLCHAIN]
set -eu
V1=/home/miller/Work/projects/Vulkan4Aros/src/abi/v1
CORE=${1:-$V1/core-pc-x86_64-llvm}
[ $# = 0 ] || shift
exec sh "$(dirname "$0")/sdk-freeze.sh" --dell "$CORE" "$@"
