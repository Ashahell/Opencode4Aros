#!/bin/sh
# Run the AROS test programs (make aros) on an AROS machine through its ReIncarnation
# spike agent, and collect PASS/FAIL lines.
#   ci/aros-test.sh            QEMU lane (spool build/vm/spool, see ci/vm-lane.sh)
#   LANE=dell ci/aros-test.sh  real hardware (spool /tmp/spike_spool_laptop)
# Programs are started directly, not with Run (see PLAN.md, Dell Run crash).
set -eu
cd "$(dirname "$0")/.."
case "${LANE:-qemu}" in
  qemu) SPOOL=build/vm/spool ;;
  dell) SPOOL=/tmp/spike_spool_laptop ;;
  *) echo "unknown LANE"; exit 2 ;;
esac
SUBMIT="python3 build/vm/spike/spike_server.py submit --spool $SPOOL --wait ${WAIT:-300}"
FX=upstream/packages/core/test/fixture
D=RAM:oct
out=$(mktemp)
set -- --exec "MakeDir $D"
for f in build/aros/tests/test_rt build/aros/tests/test_golden build/aros/tests/test_noise build/aros/tests/test_replay \
         build/aros/tests/test_store build/aros/tests/test_sse upstream/packages/cli-rs/parity/fixtures/F.7/folds.json \
         $FX/noise-xx-vectors.json $FX/link-v1-transcript.json tests/fixtures/*.json; do
  set -- "$@" --put "$f:$D/$(basename "$f")"
done
fixtures=""
for f in tests/fixtures/*.json; do fixtures="$fixtures $D/$(basename "$f")"; done
set -- "$@" --exec "Stack 1048576" \
  --exec "$D/test_rt >$D/rt.out" \
  --exec "$D/test_golden >$D/golden.out" \
  --exec "$D/test_noise $D/noise-xx-vectors.json $D/link-v1-transcript.json >$D/noise.out" \
  --exec "$D/test_replay$fixtures >$D/replay.out" \
  --exec "$D/test_store $D/folds.json >$D/store.out" \
  --exec "$D/test_sse $D/server-v2.json >$D/sse.out" \
  --exec "Type $D/rt.out $D/golden.out $D/noise.out $D/replay.out $D/store.out $D/sse.out"
$SUBMIT --chunked-put "$@" >"$out" 2>&1 || true
grep -E "^ +(PASS|FAIL)|replay:|RESULT|TIMEOUT|error" "$out" | sed 's/^ *//'
n_pass=$(grep -cE "^ +PASS (rt|golden|noise|replay|store|sse)" "$out" || true)
rm -f "$out"
if [ "$n_pass" = 6 ]; then echo "PASS aros-test (${LANE:-qemu}): 6/6 programs"; exit 0; fi
echo "FAIL aros-test (${LANE:-qemu}): $n_pass/6 programs passed"; exit 1
