#!/bin/sh
# test_worker.sh BASE WORKER - the machine worker against a live `opencode serve` started with
# OPENCODE_FLAGS=machines and password "pw". Adds machine "ocw", runs WORKER with a scratch home:
# join, online, reconnect with the paired identity.
#   OPENCODE_FLAGS=machines tests/live/with-server.sh tests/live/test_worker.sh @BASE build/host/ocworker
BASE=$1; W=$2
T=$(mktemp -d); H=$T/home; mkdir -p "$H"; printf 'from the worker\n' > "$H/hello.txt"
pass=0; fail=0
check() { if [ "$1" = 0 ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL $2"; fi; }
api() { curl -s -u opencode:pw "$@"; }

join=$(api -X POST -H 'content-type: application/json' -d "{\"name\":\"ocw\",\"reach\":[{\"type\":\"url\",\"url\":\"$BASE\"}]}" \
  "$BASE/api/experimental/machine" | python3 -I -c 'import json,sys; print(json.load(sys.stdin)["data"]["join"])')
case "$join" in ocjoin_*) check 0 ;; *) check 1 "machine add: $join"; exit 1 ;; esac
printf '%s\n' "$join" > "$T/join"

"$W" "$BASE" "@$T/join" "$T/id" "HOME=$H" SECS=40 > "$T/w1.log" 2>&1 & wp=$!
i=0; until grep -q welcomed "$T/w1.log"; do i=$((i+1)); [ $i -gt 50 ] && break; sleep 0.2; done
check "$(grep -q 'welcomed as "ocw" (join)' "$T/w1.log"; echo $?)" "join welcomed"
i=0; until api "$BASE/api/experimental/machine" | grep -q '"connected"\|"online"'; do i=$((i+1)); [ $i -gt 25 ] && break; sleep 0.2; done
ML=$(api "$BASE/api/experimental/machine")
echo "machines: $(printf %s "$ML" | head -c 300)"

# the server's file routes take only local locations, so machine files are reached by the agent's tools
# (tests/live/machine_drive.py drives that with a model); here: the home sees the worker online
check "$(printf %s "$ML" | grep -q '"id":"ocw","status":{"type":"online","os":"linux"'; echo $?)" "machine online"

# reconnect: stop the worker, start it again with "-"
kill $wp; wait $wp 2>/dev/null
"$W" "$BASE" - "$T/id" "HOME=$H" SECS=15 > "$T/w2.log" 2>&1 & wp=$!
i=0; until grep -q welcomed "$T/w2.log"; do i=$((i+1)); [ $i -gt 50 ] && break; sleep 0.2; done
check "$(grep -q '(reconnect)' "$T/w2.log"; echo $?)" "reconnect welcomed"
sleep 1
check "$(api "$BASE/api/experimental/machine" | grep -q '"id":"ocw","status":{"type":"online"'; echo $?)" "online after reconnect"
kill $wp; wait $wp 2>/dev/null

# default identity (HOME/.config/opencode/machine.key, owner-only) and "- -": the stored server address
api -X POST -H 'content-type: application/json' -d "{\"name\":\"ocw2\",\"reach\":[{\"type\":\"url\",\"url\":\"$BASE\"}]}" \
  "$BASE/api/experimental/machine" | python3 -I -c 'import json,sys; print(json.load(sys.stdin)["data"]["join"])' > "$T/join2"
HOME=$T "$W" "$BASE" "@$T/join2" "HOME=$H" ONCE SECS=5 > "$T/w3.log" 2>&1
check "$(grep -q 'welcomed as "ocw2" (join)' "$T/w3.log"; echo $?)" "join with the default identity"
K=$T/.config/opencode/machine.key
check "$( [ "$(stat -c %a "$K" 2>/dev/null)" = 600 ] && [ -s "$K.home" ] && grep -qx "$BASE" "$K.url"; echo $?)" "key 600, .home and .url stored"
HOME=$T "$W" - - "HOME=$H" ONCE SECS=5 > "$T/w4.log" 2>&1
check "$(grep -q 'welcomed as "ocw2" (reconnect)' "$T/w4.log"; echo $?)" "restart with - -"
echo "worker log:"; sed 's/^/  /' "$T/w1.log" "$T/w2.log" "$T/w3.log" "$T/w4.log"
rm -rf "$T"
echo "$( [ $fail = 0 ] && echo PASS || echo FAIL ) worker-live: $((pass+fail)) checks, $fail failure(s)"
[ $fail = 0 ]
