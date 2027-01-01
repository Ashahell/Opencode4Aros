#!/bin/sh
# build.sh NAME ROOT... - generate the C and Blood types for ROOTs, build and run difftest on Linux.
# Output: build/s19/NAME. DOCS=n made and damaged documents (default 20000).
set -e
cd "$(dirname "$0")"; S=$PWD; R=$S/../..; N=${1:?NAME}; shift; O=$R/build/s19/$N; B=${BLOOD_BIN:-$HOME/.blood/bin/blood}
rm -rf "$O"; mkdir -p "$O/p"; cp package.blood rt.blood "$O/p/"
python3 gen.py $R/upstream/packages/protocol/openapi.json "$O/p/types.blood" "$@"
for r in "$@"; do echo "R(oc_$(echo "$r" | tr -c 'A-Za-z0-9\n' _))"; done > "$O/roots.inc"
python3 - $R/ocore/gen/oc_types.c > "$O/types.c" <<'P'
import re, sys
print(re.sub(r'out->raw = j;(?=\n    (v = |return))', 'out->raw = NULL;', open(sys.argv[1]).read()))
P
t0=$(date +%s%N); (cd "$O/p" && "$B" build --staticlib --emit-header ot.h -o "$O/libot.a")
echo "Blood build: $(( ($(date +%s%N) - t0) / 1000000 )) ms, $(wc -l < "$O/p/types.blood") generated lines"
cc -std=gnu99 -O2 -g -w -I"$O" -I"$O/p" -I$R/ocore/include -I$R/ocore/gen difftest.c "$O/types.c" $R/ocore/src/oc_rt.c "$O/libot.a" -ljansson -lm -lpthread -o "$O/difftest"
python3 docs.py "$O/docs" "${DOCS:-20000}" "$@"
"$O/difftest" "$O/docs"
