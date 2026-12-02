#!/bin/sh
# run.sh TEST_NET - starts the mock server, runs test_net against it, stops the server.
set -e
d=$(mktemp -d)
python3 -I "$(dirname "$0")/mock_server.py" "$d/port" & pid=$!
trap 'kill $pid 2>/dev/null; rm -rf "$d"' EXIT
i=0; while [ ! -s "$d/port" ] && [ $i -lt 100 ]; do sleep 0.05; i=$((i+1)); done
# a port nothing listens on: bind and release one
dead=$(python3 -I -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
"$1" "$(cat "$d/port")" "$dead"
