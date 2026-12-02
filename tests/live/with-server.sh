#!/bin/sh
# with-server.sh CMD... - runs CMD with a throwaway `opencode serve` (password "pw") on a
# free loopback port; "@BASE" in the arguments becomes its address. Isolated XDG dirs.
set -e
S=$(mktemp -d); mkdir -p "$S/w"
port=$(python3 -I -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
(cd "$S/w" && XDG_CONFIG_HOME=$S/c XDG_DATA_HOME=$S/d XDG_STATE_HOME=$S/s XDG_CACHE_HOME=$S/k OPENCODE_PASSWORD=pw \
  exec opencode serve --hostname 127.0.0.1 --port "$port" >"$S/log" 2>&1) & pid=$!
trap 'kill $pid 2>/dev/null; rm -rf "$S"' EXIT
i=0; until curl -s -o /dev/null -u opencode:pw "http://127.0.0.1:$port/api/location"; do i=$((i+1)); [ $i -gt 100 ] && exit 1; sleep 0.2; done
cmd=""; for a in "$@"; do cmd="$cmd '$(printf %s "$a" | sed "s|@BASE|http://127.0.0.1:$port|g")'"; done
eval "$cmd"
