#!/bin/sh
# Daily upstream check (ci/systemd/opencode-aros-upstream.timer): when upstream has a newer tag,
# run ci/upstream.sh latest --release (gen, tests, gates, a signed dev release in build/dist).
# Nothing is committed or published. Log: build/upstream/cron-<date>.log; a desktop notice
# (notify-send) says what happened when a new tag was found.
cd "$(dirname "$0")/.."
PATH=$HOME/.local/share/mise/shims:$HOME/.local/bin:$PATH
export PATH
mkdir -p build/upstream
LOG=build/upstream/cron-$(date +%Y-%m-%d).log
note() { command -v notify-send >/dev/null && notify-send "OpenCode for AROS" "$1"; echo "$1" >>"$LOG"; }
{ date; ci/upstream.sh; } >>"$LOG" 2>&1
case $? in
  5) exit 0 ;;                    # no newer tag
  0) ;;
  *) note "upstream check failed (see $LOG)"; exit 1 ;;
esac
if ci/upstream.sh latest --release >>"$LOG" 2>&1; then
  note "$(grep '^PASS release' "$LOG" | tail -1); review, commit and publish"
else
  note "new upstream tag: $(grep '^FAIL' "$LOG" | tail -1) (log: $LOG)"
  exit 1
fi
