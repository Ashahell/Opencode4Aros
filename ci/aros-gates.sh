#!/bin/sh
# Release gates for AROS artifacts (CONTRIBUTING.md):
#   1. no old-ABI library calls: `mov %rax,%r12` before an LVO call means the r12-base ABI;
#      ABI v1 passes the base as the last C argument;
#   2. libpthread never linked (its init calls a stdc.library LVO older guests lack).
# Usage: ci/aros-gates.sh FILE...   (static libraries and executables)
set -eu
cd "$(dirname "$0")/.."
. ci/aros-env.sh
fail=0
for f in "$@"; do
  r12=$("$AROS_TOOLCHAIN/bin/llvm-objdump" -d --no-show-raw-insn "$f" 2>/dev/null | grep -c 'mov[q]* *%rax, *%r12' || true)
  pth=$("$AROS_TOOLCHAIN/bin/llvm-nm" "$f" 2>/dev/null | grep -c '__pthread_Init_Func' || true)
  if [ "$r12" != 0 ] || [ "$pth" != 0 ]; then
    echo "FAIL gate $f: r12=$r12 pthread=$pth"; fail=1
  fi
done
[ $fail = 0 ] && echo "PASS gates: $# file(s), r12=0, libpthread absent"
exit $fail
