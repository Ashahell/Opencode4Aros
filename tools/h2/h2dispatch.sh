#!/bin/sh
# h2dispatch.sh - run a task with a Harness² tree against a git repository without touching it.
#
#   h2dispatch.sh --repo DIR --tree DIR --task FILE --out DIR [--ref REV] [--wip]
#                 [--copy PATH]... [--harvest PATH]... [--env NAME]... [--keep-ws]
#                 [--vm LANE [--vm-no-ledger-mirror]]
#                 [-- h2run options, e.g. model=PROVIDER/MODEL secs=N]
#
# As the reference does (jb_opencode_runner.py), the run gets a fresh workspace outside any git
# repository, and the repository is only read:
#   1. R=$TMPDIR/h2ws.XXXXXX; the harness goes in R/ws, a clone of --repo at --ref (default its
#      HEAD) in R/ws/repo. --wip adds the repo's uncommitted changes and untracked files (needs
#      --ref HEAD); --copy adds an ignored path (Docs/, build/m2) as it is in the repo.
#   2. The task text gets a preamble naming R/ws/repo, and every "<repo path>" and "~/<repo path
#      below home>" in it is rewritten to R/ws/repo.
#   3. A private `opencode serve` runs in a bubblewrap sandbox: the whole filesystem read-only
#      except R, a private /tmp, the credential stores hidden (OpenCode's own, gh, ssh, gpg,
#      git-credentials) and the D-Bus sockets and /run/user hidden (systemd-run --user would
#      start a process outside), so neither a file tool nor a shell command can write outside R,
#      and the session cannot reach the user's unsandboxed OpenCode servers with their
#      passwords. The sandbox is checked before every run (a write outside R, a user-bus call and
#      a read of OpenCode's credentials must all fail) and the run stops if it is not. Its environment is cleared (PATH, HOME, LANG kept) and its state is fresh: free
#      opencode/* models work as they are; for another provider pass its key variable with --env
#      (e.g. --env NVIDIA_API_KEY).
#   4. h2run installs the harness (guarded, fenced, removed afterwards) and runs the task.
#   5. --out gets: changes.patch (everything the run changed in R/ws/repo, against what was
#      staged), status.txt, trajectory.txt, h2run.log, server.log, and each --harvest path
#      (ignored files the run wrote, e.g. build/m2). Review it, then: git -C REPO apply changes.patch
#   6. R is deleted (--keep-ws keeps it).
#
# --vm LANE: the session may ask for boots of VM lane LANE; the sandbox stays exactly as it is.
# After the sandbox check, tools/h2/h2vmbroker.py runs unsandboxed beside the run: the session
# writes R/vm/req/<id>.json, the broker checks it against the owner's grant and ledger, runs the
# project's own lane runner on a private snapshot of the clone (its `make` back in this sandbox),
# stops the lane and answers in R/vm/res/<id>/. The lane is stopped on exit and on a signal;
# --out gets vm/ (requests and answers) and vm-broker.log, and status.txt says what happened to
# the ledger. Each boot's ledger line is also appended to the real repo's ledger (the grant is a
# real budget); --vm-no-ledger-mirror leaves the real ledger alone (only read).
# Configuration (H2_VM_RUNNER, H2_VM_GRANT, H2_VM_LEDGER, ...): see h2vmbroker.py and
# docs/h2-vm-boot-broker.md.
#
# H2RUN names the h2run binary (default build/host/h2run beside this script's checkout),
# H2_OPENCODE the opencode binary (default: opencode on PATH), H2_BWRAP bubblewrap (default bwrap).
set -u
here=$(cd "$(dirname "$0")/../.." && pwd)
H2RUN=${H2RUN:-$here/build/host/h2run}
OPENCODE=${H2_OPENCODE:-$(command -v opencode)}
BWRAP=${H2_BWRAP:-bwrap}
die() { echo "h2dispatch: $*" >&2; exit 10; }

# the sandbox: read-only everything, writable R, private /tmp, hidden credential stores
H2_HIDE=
. "$here/tools/h2/h2sandbox.sh"

# internal, for --vm: the lane runner's `make` (and only that) runs here, in the same sandbox with
# the broker's private snapshot ROOT as the one writable tree; H2_VM_PASSENV names the variables
# it keeps (default: the AROS toolchain's, VK4A AROS_* MAKEFLAGS)
if [ "${1:-}" = --sandbox-exec ]; then
    [ $# -ge 4 ] || die "--sandbox-exec ROOT DIR COMMAND..."
    R=$(cd "$2" && pwd -P) || die "no $2"; WS=$(cd "$3" && pwd -P) || die "no $3"; shift 3
    case $WS/ in "$R"/*) ;; *) die "--sandbox-exec: $WS is not inside $R";; esac
    SRV=$R/srv; mkdir -p "$SRV/c" "$SRV/d" "$SRV/s" "$SRV/k" "$SRV/tmp"; OPENCODE=
    set -f
    for n in $(env | sed -n 's/^\([A-Za-z_][A-Za-z0-9_]*\)=.*/\1/p'); do
        for p in ${H2_VM_PASSENV:-VK4A AROS_* MAKEFLAGS}; do
            # shellcheck disable=SC2254 # $p is a pattern
            case $n in $p) eval "v=\${$n}"; set -- --setenv "$n" "$v" "$@"; break;; esac
        done
    done
    set +f
    sandbox "$@"
    exit $?
fi

repo= tree= task= out= ref= wip=0 keep=0 copies= harvests= envs= vm= mirror=1
while [ $# -gt 0 ]; do
    case $1 in
        --repo) repo=$2; shift 2 ;;
        --tree) tree=$2; shift 2 ;;
        --task) task=$2; shift 2 ;;
        --out) out=$2; shift 2 ;;
        --ref) ref=$2; shift 2 ;;
        --wip) wip=1; shift ;;
        --copy) copies="$copies
$2"; shift 2 ;;
        --harvest) harvests="$harvests
$2"; shift 2 ;;
        --env) case $2 in *[!A-Za-z0-9_]*|'') die "--env $2 is not a variable name";; esac; envs="$envs $2"; shift 2 ;;
        --keep-ws) keep=1; shift ;;
        --vm) case ${2:-} in *[!a-z0-9]*|'') die "--vm ${2:-} is not a lane name";; esac; vm=$2; shift 2 ;;
        --vm-no-ledger-mirror) mirror=0; shift ;;
        --) shift; break ;;
        *) die "unknown argument $1" ;;
    esac
done
[ -n "$repo" ] && [ -n "$tree" ] && [ -n "$task" ] && [ -n "$out" ] || die "need --repo, --tree, --task and --out"
[ -x "$H2RUN" ] || die "no h2run at $H2RUN (make build/host/h2run)"
[ -n "$OPENCODE" ] && [ -x "$OPENCODE" ] || die "no opencode binary (H2_OPENCODE)"
command -v "$BWRAP" >/dev/null || die "no bubblewrap ($BWRAP); the run is not started without a sandbox"
[ -d "$tree" ] && [ -f "$task" ] || die "no tree $tree or task $task"
repo=$(cd "$repo" && git rev-parse --show-toplevel) || die "$repo is not a git repository"
[ -e "$out" ] && die "$out exists; give a fresh --out"
head=$(git -C "$repo" rev-parse HEAD) || die "cannot read HEAD of $repo"
ref=${ref:-HEAD}
rev=$(git -C "$repo" rev-parse --verify "$ref^{commit}") || die "no commit $ref in $repo"
[ $wip = 1 ] && [ "$rev" != "$head" ] && die "--wip stages uncommitted changes against HEAD; --ref must be HEAD"
[ $mirror = 0 ] && [ -z "$vm" ] && die "--vm-no-ledger-mirror needs --vm"
[ -n "$vm" ] && { [ -f "$here/tools/h2/h2vmbroker.py" ] && command -v python3 >/dev/null || die "--vm needs python3 and tools/h2/h2vmbroker.py"; }
case $out in /*) ;; *) out=$PWD/$out ;; esac
# AROS projects (.aros-project at the repo root): the guardrails are not optional (2026-12-22,
# after AROS PR #2868; Vulkan4AROS tools/archguard). The deployed aros-architecture skill must
# match its source, the repo must be wired to its gate, and the tree must carry a current copy
# of the skill. The run's changes.patch is committed in the real repo, through its git hooks.
if [ -f "$repo/.aros-project" ]; then
    SK=$HOME/.agents/skills/aros-architecture
    AG_INSTALL=${H2_ARCHGUARD_INSTALL:-$HOME/Work/projects/Vulkan4Aros/tools/archguard/install.sh}
    [ -x "$SK/aros_gate.sh" ] || die "AROS project: $SK/aros_gate.sh is not deployed (run $AG_INSTALL)"
    [ -f "$AG_INSTALL" ] || die "AROS project: no $AG_INSTALL to check the deployed skill against (set H2_ARCHGUARD_INSTALL)"
    sh "$AG_INSTALL" --check >&2 || die "AROS project: the deployed aros-architecture skill is stale (run $AG_INSTALL)"
    (cd "$repo" && "$SK/aros_gate.sh" check) >&2 || die "AROS project: $repo is not wired to its gate"
    diff -rq "$SK" "$tree/skills/aros-architecture" >/dev/null 2>&1 \
        || die "AROS project: the tree's skills/aros-architecture is missing or differs from $SK (the launcher must copy it fresh)"
fi

R=$(mktemp -d "${TMPDIR:-/tmp}/h2ws.XXXXXX") || die "no workspace"
WS=$R/ws; SRV=$R/srv
mkdir -p "$WS" "$SRV/c" "$SRV/d" "$SRV/s" "$SRV/k" "$SRV/tmp"
git -C "$WS" rev-parse --git-dir >/dev/null 2>&1 && { rm -rf "$R"; die "$WS is inside a git repository"; }
spid= hpid= bpid= P=
fin() {
    if [ -n "$vm" ]; then
        # the session first, then the broker (it stops a running boot and the lane), then the server
        [ -n "$hpid" ] && kill "$hpid" 2>/dev/null && wait "$hpid" 2>/dev/null
        [ -n "$bpid" ] && kill "$bpid" 2>/dev/null && wait "$bpid" 2>/dev/null
        [ -n "$P" ] && [ -f "$P/broker.log" ] && [ -d "$out" ] && cp "$P/broker.log" "$out/vm-broker.log"
        [ -n "$P" ] && { if [ $keep = 1 ]; then echo "h2dispatch: broker state kept: $P"; else rm -rf "$P"; fi; }
    fi
    [ -n "$spid" ] && kill "$spid" 2>/dev/null && wait "$spid" 2>/dev/null
    [ -f "$SRV/log" ] && [ -d "$out" ] && cp "$SRV/log" "$out/server.log"
    if [ $keep = 1 ]; then echo "h2dispatch: workspace kept: $R"; else rm -rf "$R"; fi
}
# the record-search plugin (Vulkan4AROS tools/archguard/opencode/aros-memory.js) goes into the
# sandbox's own OpenCode config, before the server starts: a plugin in the harness tree is
# installed after the project is opened, too late for the first prompt
if [ -f "$repo/.aros-project" ] && [ -f "$SK/opencode/aros-memory.js" ]; then
    mkdir -p "$SRV/c/opencode/plugins" && cp "$SK/opencode/aros-memory.js" "$SRV/c/opencode/plugins/" \
        || { rm -rf "$R"; die "cannot install the record-search plugin"; }
fi
trap fin EXIT
trap 'exit 130' INT TERM
mkdir -p "$out"

# 1. stage (the repo is only read)
git clone --quiet --no-hardlinks --no-checkout "$repo" "$WS/repo" || die "clone failed"
git -C "$WS/repo" checkout --quiet --detach "$rev" || die "checkout $rev failed"
if [ $wip = 1 ]; then
    git -C "$repo" diff --binary HEAD > "$R/wip.patch"
    [ -s "$R/wip.patch" ] && { git -C "$WS/repo" apply --whitespace=nowarn "$R/wip.patch" || die "the uncommitted changes do not apply"; }
    (cd "$repo" && git ls-files -z --others --exclude-standard | tar --null -T - -cf -) | tar -C "$WS/repo" -xf - \
        || die "copying untracked files failed"
    rm -f "$R/wip.patch"
fi
printf '%s\n' "$copies" | while IFS= read -r p; do
    [ -z "$p" ] && continue
    case $p in /*|*..*) die "--copy $p must be a path inside the repo";; esac
    [ -e "$repo/$p" ] || die "--copy $p: not in $repo"
    tar -C "$repo" -cf - "$p" | tar -C "$WS/repo" -xf - || die "--copy $p failed"
done || exit 10
# the staged state, as a tree object, so the patch holds only the run's changes; HEAD stays $rev
git -C "$WS/repo" add -A && base=$(git -C "$WS/repo" write-tree) && git -C "$WS/repo" reset -q || die "cannot record the staged state"

# 2. the task, pointed at the copy
rel_home=${repo#"$HOME"/}
{
    printf 'Your working copy of %s is %s/repo, staged at commit %s.\n' "$repo" "$WS" "$rev"
    printf 'Wherever this task names %s, use %s/repo: the original cannot be reached from this session.\n\n' "$repo" "$WS"
    sed -e "s|$repo|$WS/repo|g" -e "s|~/$rel_home|$WS/repo|g" "$task"
} > "$out/task.txt"

# 3. the sandbox (defined above), checked before anything runs in it
# the check: inside, R is writable and nothing else is; stop if the sandbox does not hold
probe=$HOME/.h2dispatch-probe-$$
sandbox sh -c 'touch "$1/ok" && ! touch "$2" 2>/dev/null && ! touch "$3/.h2probe" 2>/dev/null && ! ls "$4" >/dev/null 2>&1 &&
    ! ls "/run/user/$5/bus" >/dev/null 2>&1 && { ! command -v systemd-run >/dev/null || ! systemd-run --user --quiet --wait true 2>/dev/null; }' \
    sh "$WS" "$probe" "$repo" "$HOME/.config/opencode/service.json" "$(id -u)" 2>/dev/null
okc=$?
if [ -e "$probe" ] || [ -e "$repo/.h2probe" ] || [ $okc != 0 ] || [ ! -e "$WS/ok" ]; then
    rm -f "$probe" "$repo/.h2probe"
    die "the sandbox does not hold (a write outside the workspace, a user-bus call or a credential read succeeded, or the workspace is not writable); not running"
fi
rm -f "$WS/ok"

# 3b. --vm: the boot broker, outside the sandbox; R/vm/req is the session's only way to it
if [ -n "$vm" ]; then
    P=$(mktemp -d "${TMPDIR:-/tmp}/h2vm.XXXXXX") || die "no broker directory"
    mkdir -p "$R/vm/req" "$R/vm/res" "$P/bin"
    { echo '#!/bin/sh'
      echo '# h2dispatch --vm: the lane runner'"'"'s make, back in the sandbox (on the broker'"'"'s snapshot)'
      printf "PATH='%s'; export PATH\n" "$(printf '%s' "$PATH" | sed "s/'/'\\\\''/g")"
      printf "exec '%s' --sandbox-exec \"\${H2_VM_SBX_ROOT:?}\" \"\$PWD\" make \"\$@\"\n" "$here/tools/h2/h2dispatch.sh"
    } > "$P/bin/make"
    chmod 755 "$P/bin/make"
    mf=; [ $mirror = 0 ] && mf=--no-mirror
    # shellcheck disable=SC2086 # $mf is empty or one flag
    python3 -I "$here/tools/h2/h2vmbroker.py" --lane "$vm" --root "$R" --priv "$P" --repo "$repo" \
        --shim "$P/bin" $mf 2>>"$P/broker.err" &
    bpid=$!
    i=0
    until [ -e "$P/ready" ]; do
        i=$((i+1)); kill -0 "$bpid" 2>/dev/null && [ $i -le 100 ] || { cat "$P/broker.err" >&2; die "the VM broker did not start"; }
        sleep 0.1
    done
    {
        printf '\nVM boots: this run may boot lane %s, but not from this session (it has no /dev/kvm and no user\n' "$vm"
        printf 'bus, on purpose). Ask the boot broker: write %s/vm/req/ID.json.tmp, then rename it to ID.json,\n' "$R"
        printf 'with {"id": "ID", "lane": "%s", "out": "<an outdir under the clone>", "reason": "...",\n' "$vm"
        printf '"timeout": SECONDS}. One boot per request, one at a time, against the owner'"'"'s grant; the\n'
        printf 'answer appears in %s/vm/res/ID/ (status, reason.txt, runner.log, out/; rc is written last).\n' "$R"
    } >> "$out/task.txt"
fi

pw=$(od -An -N16 -tx1 /dev/urandom | tr -d ' \n')
port=$(python3 -I -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])') || die "no free port"
pass=
for e in $envs; do eval "v=\${$e-}"; [ -n "$v" ] && pass="$pass --setenv $e $v" || echo "h2dispatch: --env $e is not set" >&2; done
# shellcheck disable=SC2086 # $pass holds --setenv pairs; key values have no spaces
sandbox $pass --setenv OPENCODE_PASSWORD "$pw" "$OPENCODE" serve --hostname 127.0.0.1 --port "$port" > "$SRV/log" 2>&1 &
spid=$!
BASE=http://127.0.0.1:$port
i=0
until curl -s -o /dev/null -u "opencode:$pw" "$BASE/api/location"; do
    i=$((i+1)); [ $i -gt 150 ] && die "the sandboxed server did not start (see server.log)"
    kill -0 "$spid" 2>/dev/null || die "the sandboxed server exited (see server.log)"
    sleep 0.2
done

# 4. the run
if [ -z "$vm" ]; then
    "$H2RUN" "$BASE" "$pw" "$tree" "$WS" "$(cat "$out/task.txt")" out="$out/trajectory.txt" "$@" > "$out/h2run.log" 2>&1
    rc=$?
else
    # in the background, so a signal stops the run (and a boot) at once rather than after it
    "$H2RUN" "$BASE" "$pw" "$tree" "$WS" "$(cat "$out/task.txt")" out="$out/trajectory.txt" "$@" > "$out/h2run.log" 2>&1 &
    hpid=$!
    wait "$hpid"; rc=$?; hpid=
    kill "$bpid" 2>/dev/null; wait "$bpid" 2>/dev/null; bpid=
fi

# 5. harvest
git -C "$WS/repo" add -A && git -C "$WS/repo" diff --cached --binary "$base" > "$out/changes.patch" \
    && git -C "$WS/repo" diff --cached --stat "$base" > "$out/status.txt" && git -C "$WS/repo" reset -q
printf '%s\n' "$harvests" | while IFS= read -r p; do
    [ -z "$p" ] && continue
    case $p in /*|*..*) echo "h2dispatch: --harvest $p skipped (must be inside the repo)" >&2; continue;; esac
    [ -e "$WS/repo/$p" ] && { mkdir -p "$out/harvest"; tar -C "$WS/repo" -cf - "$p" | tar -C "$out/harvest" -xf -; }
done
if [ -n "$vm" ]; then
    cp -r "$R/vm" "$out/vm" 2>/dev/null
    { echo "vm: --vm $vm"; cat "$P/summary.txt" 2>/dev/null || echo "vm: the broker left no summary"; } >> "$out/status.txt"
fi
echo "h2dispatch: h2run exit $rc; $(wc -l < "$out/status.txt") lines of change stat; results in $out"
echo "h2dispatch: review, then apply with: git -C $repo apply $out/changes.patch"
exit $rc
