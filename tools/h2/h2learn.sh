#!/bin/sh
# h2learn.sh - run Harness²'s learning loop (h2seq with an improvement library) on a benchmark,
# with the OpenCode server in the same sandbox as h2dispatch.sh.
#
#   h2learn.sh --bench FILE --tree DIR --library DIR --out DIR [--domain NAME] [--hide DIR]...
#              [--env NAME]... [--keep-ws] [-- h2seq options, e.g. k=1 model=P/M task=ID secs=N]
#
# For each task in --bench (format: h2/h2_lbench.h), h2seq makes base rollouts with the --tree
# harness, proposes and probes harness edits, composes and selects one, judges it with the task's
# checks, and adds the adopted harness and a distilled lesson to --library/<domain>. The next
# task's proposer reads what is there, so the harness carries what earlier tasks taught it.
# Rerunning with the same --out resumes (delivered rollouts are cached in --out/runs).
#
#   1. R=$TMPDIR/h2learn.XXXXXX; the rollouts' workspaces go below R/work (the WORKROOT).
#   2. A private `opencode serve` runs in the h2dispatch sandbox (tools/h2/h2sandbox.sh): only R
#      is writable, credentials and user buses are hidden, and each --hide DIR is hidden too
#      (e.g. the repository a task's snapshot came from, so its later commits stay unseen). The
#      sandbox is checked first: a write outside R and a read of a hidden path must fail.
#      Task setup commands and checks run in shells on that server, so inside the sandbox.
#      While a rollout runs, the other rollouts' workspaces are closed and the shared temporary
#      directories start empty (tools/h2/h2isolate.sh).
#   3. h2seq runs outside the sandbox (it only talks to the server) and writes --out and
#      --library. --env passes a provider key or OPENCODE_CONFIG through to the server.
#   4. R is deleted (--keep-ws keeps it). --out gets h2seq-TAG.log and server-TAG.log, TAG
#      being the task= option's value (or "all") plus a timestamp, so a run per task, or a
#      rerun, never overwrites an earlier run's logs; h2seq.log and server.log are links to
#      the newest pair.
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
H2SEQ=${H2SEQ:-$here/build/host/h2seq}
OPENCODE=${H2_OPENCODE:-$(command -v opencode)}
BWRAP=${H2_BWRAP:-bwrap}
die() { echo "h2learn: $*" >&2; exit 10; }
. "$here/tools/h2/h2sandbox.sh"

bench= tree= lib= out= domain=local keep=0 envs= H2_HIDE=
while [ $# -gt 0 ]; do
    case $1 in
        --bench) bench=$2; shift 2 ;;
        --tree) tree=$2; shift 2 ;;
        --library) lib=$2; shift 2 ;;
        --out) out=$2; shift 2 ;;
        --domain) domain=$2; shift 2 ;;
        --hide) [ -d "$2" ] || die "--hide $2 is not a directory"; H2_HIDE="$H2_HIDE $(cd "$2" && pwd -P)"; shift 2 ;;
        --env) case $2 in *[!A-Za-z0-9_]*|'') die "--env $2 is not a variable name";; esac; envs="$envs $2"; shift 2 ;;
        --keep-ws) keep=1; shift ;;
        --) shift; break ;;
        *) die "unknown argument $1" ;;
    esac
done
[ -n "$bench" ] && [ -n "$tree" ] && [ -n "$lib" ] && [ -n "$out" ] || die "need --bench, --tree, --library and --out"
[ -x "$H2SEQ" ] || die "no h2seq at $H2SEQ (make build/host/h2seq)"
[ -n "$OPENCODE" ] && [ -x "$OPENCODE" ] || die "no opencode binary (H2_OPENCODE)"
command -v "$BWRAP" >/dev/null || die "no bubblewrap ($BWRAP); nothing runs without a sandbox"
[ -f "$bench" ] && [ -d "$tree" ] || die "no bench $bench or tree $tree"
for v in bench tree lib out; do
    eval "p=\$$v"; case $p in /*) ;; *) eval "$v=\$PWD/\$p" ;; esac
done
mkdir -p "$out" "$lib" || die "cannot make $out or $lib"

R=$(mktemp -d "${TMPDIR:-/tmp}/h2learn.XXXXXX") || die "no workspace"
WS=$R/work; SRV=$R/srv
mkdir -p "$WS" "$SRV/c" "$SRV/d" "$SRV/s" "$SRV/k" "$SRV/tmp"
cp "$here/tools/h2/h2isolate.sh" "$SRV/isolate.sh" || { rm -rf "$R"; die "no tools/h2/h2isolate.sh"; }
tag=all
for a in "$@"; do case $a in task=*) tag=${a#task=} ;; esac; done
tag=$(printf '%s' "$tag" | tr -c 'A-Za-z0-9_.-' '_')-$(date +%Y%m%d-%H%M%S)
# a plain log from an older h2learn is kept, not replaced by the link
for f in h2seq server; do
    [ -f "$out/$f.log" ] && [ ! -L "$out/$f.log" ] && mv "$out/$f.log" "$out/$f-earlier-$(date +%Y%m%d-%H%M%S).log"
done
spid=
fin() {
    [ -n "$spid" ] && kill "$spid" 2>/dev/null && wait "$spid" 2>/dev/null
    [ -f "$SRV/log" ] && cp "$SRV/log" "$out/server-$tag.log" && ln -sfn "server-$tag.log" "$out/server.log"
    for d in "$WS"/runs/* "$WS"/proposer/*; do [ -d "$d" ] && chmod u+rwx "$d"; done    # a stopped run leaves them closed
    if [ $keep = 1 ]; then echo "h2learn: workspace kept: $R"; else rm -rf "$R"; fi
}
# a harness with the AROS rules also gets the command guard, as in h2dispatch.sh
SK=$HOME/.agents/skills/aros-architecture
if [ -d "$tree/skills/aros-architecture" ]; then
    aros_plugins "$SK" aros-guard.js || { rm -rf "$R"; die "cannot install the AROS command guard from $SK"; }
fi
trap fin EXIT
trap 'exit 130' INT TERM

# the check: R writable, nothing else, every hidden path unreadable
probe=$HOME/.h2learn-probe-$$
sandbox sh -c 'touch "$1/ok" && ! touch "$2" 2>/dev/null && ! ls "$3" >/dev/null 2>&1' \
    sh "$WS" "$probe" "$HOME/.config/opencode/service.json" 2>/dev/null
okc=$?
for d in $H2_HIDE; do
    [ -n "$(sandbox sh -c 'ls -A "$1"' sh "$d" 2>/dev/null)" ] && okc=1
done
if [ -e "$probe" ] || [ $okc != 0 ] || [ ! -e "$WS/ok" ]; then
    rm -f "$probe"
    die "the sandbox does not hold (a write outside the workspace or a hidden read succeeded); not running"
fi
rm -f "$WS/ok"

pw=$(od -An -N16 -tx1 /dev/urandom | tr -d ' \n')
port=$(python3 -I -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])') || die "no free port"
pass=
for e in $envs; do eval "v=\${$e-}"; [ -n "$v" ] && pass="$pass --setenv $e $v" || echo "h2learn: --env $e is not set" >&2; done
# shellcheck disable=SC2086 # $pass holds --setenv pairs; values have no spaces
sandbox $pass --setenv OPENCODE_PASSWORD "$pw" "$OPENCODE" serve --hostname 127.0.0.1 --port "$port" > "$SRV/log" 2>&1 &
spid=$!
BASE=http://127.0.0.1:$port
i=0
until curl -s -o /dev/null -u "opencode:$pw" "$BASE/api/location"; do
    i=$((i+1)); [ $i -gt 150 ] && die "the sandboxed server did not start (see server.log)"
    kill -0 "$spid" 2>/dev/null || die "the sandboxed server exited (see server.log)"
    sleep 0.2
done

ln -sfn "h2seq-$tag.log" "$out/h2seq.log"
"$H2SEQ" "$BASE" "$pw" "$bench" "$tree" "$WS" "$out" library="$lib" domain="$domain" isolate="$SRV/isolate.sh" "$@" > "$out/h2seq-$tag.log" 2>&1
rc=$?
echo "h2learn: h2seq exit $rc; results in $out, library in $lib (domain $domain)"
exit $rc
