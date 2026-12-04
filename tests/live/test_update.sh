#!/bin/sh
# OCUpdate end to end on the host: a local HTTP feed signed with the fixture key (channel "test"),
# CHECK, FETCH, APPLY, ROLLBACK, a tampered feed, a wrong archive and an up-to-date feed.
#   tests/live/test_update.sh        (builds build/host/ocupdate first)
set -u
cd "$(dirname "$0")/../.."
make -s build/host/ocupdate >/dev/null || exit 1
T=build/host/update-live
rm -rf build/host/update-live
mkdir -p $T/inst $T/v2/Catalogs/deutsch $T/srv/test
KEY=tests/fixtures/update/test-release.key
fails=0 checks=0
ok() { checks=$((checks + 1)); if [ "$1" = 0 ]; then :; else fails=$((fails + 1)); echo "FAIL: $2"; fi; }
is() { [ "$(cat "$1" 2>/dev/null)" = "$2" ]; ok $? "$1 should be '$2', is '$(cat "$1" 2>/dev/null)'"; }

printf 'binary v1' >$T/inst/OpenCode
cp build/host/ocupdate $T/inst/OCUpdate
printf 'binary v2' >$T/v2/OpenCode
printf 'catalog v2' >$T/v2/Catalogs/deutsch/OpenCode.catalog
cp build/host/ocupdate $T/v2/OCUpdate
python3 tools/release/ocrelease.py package $T/v2 $T/srv/app.lha >/dev/null

port=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
python3 -m http.server "$port" --bind 127.0.0.1 -d $T/srv >/dev/null 2>&1 &
srv=$!
trap 'kill "$srv" 2>/dev/null' EXIT
for _ in 1 2 3 4 5 6 7 8 9 10; do curl -s -o /dev/null "http://127.0.0.1:$port/" && break; sleep 0.3; done

feed() {   # feed VERSION [ARCHIVE-URL]   (HMIN: the feed's host_min)
  python3 tools/release/ocrelease.py feed --key $KEY --channel test --target host --version "$1" --host-min "${HMIN:-}" \
    --url "${2:-http://127.0.0.1:$port/app.lha}" --archive $T/srv/app.lha --notes /dev/stdin \
    -o $T/srv/test/host.json >/dev/null <<EOF
Test release $1.
EOF
}
U="$T/inst/OCUpdate DIR=$T/inst FEED=http://127.0.0.1:$port/{channel}/{target}.json CHANNEL=test"

feed 0.9.0
out=$($U CHECK); ok $? "CHECK finds 0.9.0: $out"
echo "$out" | grep -q 'OpenCode 0.9.0 is available'; ok $? "CHECK text: $out"
echo "$out" | grep -q 'Test release 0.9.0.'; ok $? "CHECK shows notes"
out=$($U FETCH); ok $? "FETCH: $out"
is $T/inst/Update/.ready 0.9.0
is $T/inst/OpenCode 'binary v1'
$U STATUS | grep -q 'update 0.9.0 is ready'; ok $? "STATUS names the ready update"
out=$($U APPLY RUN); ok $? "APPLY: $out"
is $T/inst/OpenCode 'binary v2'
is $T/inst/Catalogs/deutsch/OpenCode.catalog 'catalog v2'
is $T/inst/Previous/OpenCode 'binary v1'
[ ! -e $T/inst/Update ]; ok $? "Update folder removed"
echo "$out" | grep -q 'would start'; ok $? "APPLY RUN starts the app"
out=$($U APPLY); [ $? = 5 ]; ok $? "APPLY with nothing ready gives 5: $out"
out=$($U ROLLBACK); ok $? "ROLLBACK: $out"
is $T/inst/OpenCode 'binary v1'
[ ! -e $T/inst/Catalogs/deutsch/OpenCode.catalog ]; ok $? "added catalog removed on rollback"

# tampered feed: notes changed after signing
sed -i 's/Test release 0.9.0./Something else./' $T/srv/test/host.json
out=$($U CHECK); [ $? = 10 ]; ok $? "tampered feed fails"
echo "$out" | grep -q 'bad signature'; ok $? "tampered feed text: $out"

# archive that does not match the feed's SHA-512
feed 0.9.0
printf 'x' >>$T/srv/app.lha
out=$($U FETCH); [ $? = 10 ]; ok $? "changed archive fails: $out"
[ ! -e $T/inst/Update/.ready ]; ok $? "nothing ready after a bad archive"

# host range: an update that needs a newer server is refused when HOST= says it is older
python3 tools/release/ocrelease.py package $T/v2 $T/srv/app.lha >/dev/null
HMIN=2.6.0 feed 0.9.0
out=$($U HOST=2.4.4 CHECK); [ $? = 10 ]; ok $? "update needing server 2.6.0 refused for 2.4.4: $out"
echo "$out" | grep -q 'needs OpenCode 2.6.0 or newer on the host, which runs 2.4.4'; ok $? "host text: $out"
out=$($U HOST=v2.6.1 CHECK); ok $? "same update accepted for server v2.6.1: $out"
out=$($U CHECK); ok $? "no HOST: not checked: $out"
$U STATUS HOST=2.4.4 | grep -q 'server 2.4.4: in range'; ok $? "STATUS: 2.4.4 in range"
$U STATUS HOST=2.3.9 | grep -q 'too old'; ok $? "STATUS: 2.3.9 too old"
$U STATUS HOST=9.0 | grep -q 'newer than this build knows'; ok $? "STATUS: 9.0 too new"

# up to date, wrong channel
python3 tools/release/ocrelease.py package $T/v2 $T/srv/app.lha >/dev/null
feed 0.8.0
out=$($U CHECK); [ $? = 5 ]; ok $? "same version: up to date: $out"
out=$($T/inst/OCUpdate DIR=$T/inst FEED=http://127.0.0.1:$port/test/host.json CHANNEL=beta CHECK); [ $? = 10 ]; ok $? "feed of another channel refused: $out"

[ $fails = 0 ] && echo "PASS update-live: $checks checks, 0 failure(s)" || echo "FAIL update-live: $checks checks, $fails failure(s)"
exit $fails
