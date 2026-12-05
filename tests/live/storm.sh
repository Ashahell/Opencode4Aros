#!/bin/sh
# storm.sh OCLIVE SECONDS - the reconnect storm (Phase 7): a throwaway server, drive.py on it
# directly, and OCLIVE in storm mode through tests/live/chaos.py, which drops, refuses and stalls
# connections until 30 s before the end.
#   storm.sh build/host/oclive 180
# With LISTEN=host:port and BASE=url (a server already running), only the proxy and drive.py
# run and OCLIVE is not started: for a client on another machine (QEMU lane, Dell).
set -e
here=$(dirname "$0")
secs=${2:-180}
if [ -n "$BASE" ]; then
  DRIVE_PAUSE=8 python3 -I "$here/drive.py" "$BASE" "${PW:-pw}" "$secs" &
  d=$!
  python3 -I "$here/chaos.py" "$LISTEN" "$(echo "$BASE" | sed 's|^http://||')" "$((secs + 20))" 50
  wait $d
  exit 0
fi
exec "$here/with-server.sh" sh -c '
  port=$(python3 -I -c "import socket; s=socket.socket(); s.bind((\"127.0.0.1\",0)); print(s.getsockname()[1])")
  python3 -I '"$here"'/chaos.py 127.0.0.1:$port $(echo "$1" | sed "s|^http://||") $(($3 + 10)) 40 & c=$!
  DRIVE_PAUSE=8 python3 -I '"$here"'/drive.py "$1" pw "$3" & d=$!
  sleep 0.5
  OCLIVE_STORM=1 "$2" http://127.0.0.1:$port pw "$3"; s=$?
  wait $d; wait $c; exit $s' storm @BASE "$1" "$secs"
