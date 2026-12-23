#!/bin/sh
# Freeze an AROS ABI v1 SDK, its host tools and an AROS clang toolchain into build/ as btrfs
# reflinks, so other projects rebuilding the shared Vulkan4Aros tree cannot pull
# them out from under this one (that happened on 2026-12-02 mid-Phase-0).
#   ci/sdk-freeze.sh CORE_TREE [TOOLCHAIN]        build/sdk: the aros-x86_64 target, AROS whose
#                                                 struct Task has tc_SpinLock (before 21200a1a87)
#   ci/sdk-freeze.sh --dell CORE_TREE [TOOLCHAIN] build/sdk-dell: AROS without it (ci/sdk-freeze-dell.sh)
# Everything is checked before anything changes, and an SDK already there is moved to
# build/<name>.old-<time>, never deleted: on 2026-12-23 a run with the wrong tree deleted the
# only SDK of the aros-x86_64 target.
set -eu
cd "$(dirname "$0")/.."
V1=/home/miller/Work/projects/Vulkan4Aros/src/abi/v1
OUT=build/sdk; want=1
[ "${1:-}" != --dell ] || { OUT=build/sdk-dell; want=0; shift; }
CORE=${1:?usage: ci/sdk-freeze.sh [--dell] CORE_TREE [TOOLCHAIN]}
TC=${2:-$V1/toolchain-llvm-x86_64}
DEV=$CORE/bin/pc-x86_64/AROS/Developer
TOOLS=$CORE/bin/linux-x86_64/tools
no() { echo "sdk-freeze: $*; nothing changed" >&2; exit 1; }

[ -f "$DEV/include/exec/tasks.h" ] || no "no SDK in $DEV"
[ -x "$TOOLS/collect-aros" ] || no "no collect-aros in $TOOLS"
"$TC/bin/clang" --version 2>/dev/null | grep -q '^Target: x86_64-unknown-aros' || no "$TC/bin/clang is not an AROS clang"
have=0; ! grep -q tc_SpinLock "$DEV/include/exec/tasks.h" || have=1
[ $have = $want ] || no "$DEV is for the other target (tc_SpinLock: $have, $OUT needs $want)"

NOW=$(date +%Y%m%d-%H%M%S)
N=$OUT.new-$NOW
mkdir -p "$N"
cp -a --reflink=auto "$DEV" "$N/Developer"
cp -a --reflink=auto "$TOOLS" "$N/tools"
cp -a --reflink=auto "$TC" "$N/toolchain"
# host tool links that point into the shared tree -> the frozen toolchain's own binaries
for l in $(find "$N/tools" -maxdepth 1 -type l -lname '/*'); do
  ln -sfn "../toolchain/bin/$(basename "$(readlink "$l")")" "$l"
done
{ echo "core=$CORE"; echo "toolchain=$TC"; date -u +frozen=%FT%TZ; } >"$N/SOURCE"
[ ! -e "$OUT" ] || mv "$OUT" "$OUT.old-$NOW"
mv "$N" "$OUT"
cat "$OUT/SOURCE"
