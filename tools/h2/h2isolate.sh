#!/bin/sh
# h2isolate.sh lock|open WORKSPACE - keep one rollout away from what the others left behind.
#
# h2learn.sh copies this into the sandbox and h2seq/h2par (isolate=PATH) run it there around each
# rollout, because all rollouts of a run share one server, so one user, one /tmp and one TMPDIR:
#   lock   empties the shared temporary directories and takes the permissions off every other
#          workspace (WORKROOT/runs/* and WORKROOT/proposer/*), so an attempt that looks around
#          with a shell does not find an earlier attempt's solution
#   open   gives the permissions back, for the judge and for whoever reads the workspaces later
# It stops accidental and casual reading. It is not a wall: the same user can undo a chmod, and
# the server's own database holds every session. Compare harnesses in separate runs if that matters.
# /tmp is only emptied inside the sandbox (its pid 1 is bwrap), never on the real machine.
# The idea is google-research/harness2 f1417de2 (Apache License 2.0), done for one shared server.
set -u
ws=${2:-}
case ${1:-}:$ws in lock:/*/runs/*|open:/*/runs/*) ;; *) echo "h2isolate: usage: h2isolate.sh lock|open /WORKROOT/runs/NAME" >&2; exit 2 ;; esac
[ -d "$ws" ] || { echo "h2isolate: no workspace $ws" >&2; exit 2; }
root=$(dirname "$(dirname "$ws")")
mode=700; [ "$1" = lock ] && mode=000
rc=0
for d in "$root"/runs/* "$root"/proposer/*; do
    [ -d "$d" ] && [ ! -L "$d" ] && [ "$d" != "$ws" ] || continue
    chmod "$mode" "$d" || rc=1
done
[ "$1" = lock ] || exit $rc
[ "$(cat /proc/1/comm 2>/dev/null)" = bwrap ] || exit $rc

# the server's own files there start with a dot and stay; its opencode/ stays, emptied
if [ -n "${TMPDIR:-}" ] && [ "$TMPDIR" != /tmp ]; then
    for p in "$TMPDIR"/*; do
        case $p in
            "$TMPDIR/opencode") rm -rf "$p"/* "$p"/.[!.]* || rc=1 ;;
            "$TMPDIR/*") ;;
            *) rm -rf "$p" || rc=1 ;;
        esac
    done
fi
# the sandbox's private /tmp, but nothing that is mounted there (a workspace or a server binary)
for p in /tmp/*; do
    case $p in /tmp/opencode-pty-*) continue ;; esac     # the server's terminals
    [ -e "$p" ] || [ -L "$p" ] || continue
    awk -v p="$p" '$5 == p || index($5, p "/") == 1 { f = 1 } END { exit !f }' /proc/self/mountinfo && continue
    rm -rf "$p" || rc=1
done
exit $rc
