#!/bin/sh
# Run the AROS test programs (make aros) on an AROS machine through its ReIncarnation
# spike agent, and collect PASS/FAIL lines.
#   ci/aros-test.sh            QEMU lane (spool build/vm/spool, see ci/vm-lane.sh)
#   LANE=dell ci/aros-test.sh  real hardware (spool build/dellvm/spool), programs from
#                              build/aros-dell (make aros-dell: the Dell's struct layout, R15)
# Programs are started directly, not with Run (see PLAN.md, Dell Run crash).
set -eu
cd "$(dirname "$0")/.."
case "${LANE:-qemu}" in
  qemu) SPOOL=build/vm/spool; T=build/aros/tests ;;
  dell) SPOOL=build/dellvm/spool; T=build/aros-dell/tests ;;
  *) echo "unknown LANE"; exit 2 ;;
esac
SUBMIT="python3 build/vm/spike/spike_server.py submit --spool $SPOOL --wait ${WAIT:-300}"
FX=upstream/packages/core/test/fixture
D=RAM:oct
out=$(mktemp)
set -- --exec "MakeDir $D"
for f in $T/test_rt $T/test_golden $T/test_noise $T/test_replay \
         $T/test_store $T/test_sse $T/test_big tests/fixtures/store/folds-2.7.0.json \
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
  --exec "$D/test_store $D/folds-2.7.0.json >$D/store.out" \
  --exec "$D/test_sse $D/server-v2.json >$D/sse.out" \
  --exec "$D/test_big >$D/big.out" \
  --exec "Type $D/rt.out $D/golden.out $D/noise.out $D/replay.out $D/store.out $D/sse.out $D/big.out"
# puts chunk on the bulk channel by themselves (spike_server do_put)
$SUBMIT "$@" >"$out" 2>&1 || true
grep -E "^ +(PASS|FAIL)|replay:|messages:|parts:|turns:|RESULT|TIMEOUT|error" "$out" | sed 's/^ *//'
n_pass=$(grep -cE "^ +PASS (rt|golden|noise|replay|store|sse|big)" "$out" || true)
rm -f "$out"
if [ "$n_pass" = 7 ]; then echo "PASS aros-test (${LANE:-qemu}): 7/7 programs"; exit 0; fi
echo "FAIL aros-test (${LANE:-qemu}): $n_pass/7 programs passed"; exit 1
