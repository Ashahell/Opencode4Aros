#!/bin/sh
# ws-slow.sh [DROP] - the PTY side of oclive's late-echo test: echoes lines like cat, but holds
# line 3 for 7 s (late) and never echoes line DROP (lost). Started by the server through
# OCLIVE_WS_SHELL; terminal echo is off so only this script answers.
stty -echo
n=0
while IFS= read -r l; do
    n=$((n + 1))
    [ "$n" = 3 ] && sleep 7
    [ "$n" = "${1:-0}" ] && continue
    printf '%s\n' "$l"
done
