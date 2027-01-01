#!/bin/sh
# h2dispatch_test.sh - h2dispatch.sh with a stub h2run and a stub server (no model): the repo is
# never written, the run's changes come back as a patch against the staged state, ignored
# outputs are harvested, and a sandbox that does not hold stops the run (with --vm too).
# a push from a linked worktree runs this with GIT_DIR set to the real repo: git here must not see it
unset $(git rev-parse --local-env-vars)
D=$(cd "$(dirname "$0")/../.." && pwd)/tools/h2/h2dispatch.sh
# not under /tmp: the sandbox gives the server a private /tmp, and the stub server lives here
mkdir -p "$(dirname "$0")/../../build"; S=$(mktemp -d "$(cd "$(dirname "$0")/../.." && pwd)/build/h2dt.XXXXXX"); fails=0
ok() { echo "PASS $1"; }; no() { echo "FAIL $1"; fails=$((fails+1)); }
R=$S/repo; mkdir -p "$R"; git -C "$R" init -q
printf 'build/\nDocs/\n' > "$R/.gitignore"; printf 'own rules\n' > "$R/AGENTS.md"; printf 'one\n' > "$R/a.txt"
git -C "$R" add -A; git -C "$R" -c user.name=t -c user.email=t@t commit -qm base
printf 'two\n' >> "$R/a.txt"; printf 'new\n' > "$R/untracked.txt"; mkdir -p "$R/Docs"; printf 'prompt\n' > "$R/Docs/p.md"
mkdir -p "$S/tree"; printf 'x\n' > "$S/tree/systemprompt.md"
printf 'Work in %s; read %s/Docs/p.md.\n' "$R" "$R" > "$S/task.md"
cat > "$S/h2run" <<'STUB'
#!/bin/sh
ws=$4; printf '%s' "$5" > "$ws/seen-task"
printf 'harness\n' > "$ws/AGENTS.md"
[ "$(cat "$ws/repo/a.txt")" = "one
two" ] && [ -f "$ws/repo/untracked.txt" ] && [ -f "$ws/repo/Docs/p.md" ] && echo staged-ok > "$ws/staged"
printf 'three\n' >> "$ws/repo/a.txt"; printf 'made\n' > "$ws/repo/made.txt"
mkdir -p "$ws/repo/build/m2"; printf 'evidence\n' > "$ws/repo/build/m2/report.md"
cp "$ws/../srv/tmp/plugins" "$ws/repo/build/m2/plugins" 2>/dev/null
cp "$ws/seen-task" "$ws/repo/build/m2/seen-task"; cp "$ws/staged" "$ws/repo/build/m2/staged" 2>/dev/null
exit 0
STUB
chmod +x "$S/h2run"
# the stub server notes which plugins its config holds when it starts
printf '#!/bin/sh\nls "$XDG_CONFIG_HOME/opencode/plugins" > "$TMPDIR/plugins" 2>/dev/null\nexec python3 -I -m http.server --bind 127.0.0.1 "$5" >/dev/null 2>&1\n' > "$S/opencode"; chmod +x "$S/opencode"
cat > "$S/nobwrap" <<'NB'
#!/bin/sh
while [ $# -gt 0 ]; do case $1 in
  --ro-bind|--bind|--setenv) shift 3;; --dev|--proc|--tmpfs|--chdir) shift 2;; --*) shift;; *) break;; esac; done
exec "$@"
NB
chmod +x "$S/nobwrap"
# a real sandbox with the bus holes left open: files are fenced, systemd-run --user is not
cat > "$S/busbwrap" <<'BB'
#!/bin/sh
n=$#; i=0
while [ $i -lt $n ]; do
  a=$1; shift; i=$((i+1))
  case $a in
    --tmpfs) b=$1; shift; i=$((i+1)); case $b in /run/user/*) ;; *) set -- "$@" --tmpfs "$b";; esac ;;
    --ro-bind) b=$1; c=$2; shift 2; i=$((i+2)); [ "$c" = /run/dbus/system_bus_socket ] || set -- "$@" --ro-bind "$b" "$c" ;;
    *) set -- "$@" "$a" ;;
  esac
done
exec bwrap "$@"
BB
chmod +x "$S/busbwrap"
export H2_OPENCODE=$S/opencode
snap() { (cd "$R" && git rev-parse HEAD && git status --porcelain && find . -path ./.git -prune -o -type f -print | sort | xargs sha256sum); }
before=$(snap)
H2RUN=$S/h2run "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/out" --wip --copy Docs --harvest build/m2 >/dev/null 2>"$S/err"; rc=$?
[ $rc = 0 ] && ok "runs (rc=0)" || no "runs (rc=$rc): $(cat "$S/err")"
[ "$before" = "$(snap)" ] && ok "the repo is untouched" || no "the repo changed"
[ "$(cat "$S/out/harvest/build/m2/staged" 2>/dev/null)" = staged-ok ] && ok "wip, untracked and --copy are staged" || no "staging"
grep -q '^+three$' "$S/out/changes.patch" && grep -q 'made.txt' "$S/out/changes.patch" && ok "the patch holds the run's changes" || no "patch"
! grep -q '^+two$' "$S/out/changes.patch" && ! grep -q 'untracked.txt' "$S/out/changes.patch" && ok "the patch leaves out what was staged" || no "patch has staged state"
! grep -q 'AGENTS.md\|report.md' "$S/out/changes.patch" && ok "harness and ignored files are not in the patch" || no "patch has harness/ignored"
[ "$(cat "$S/out/harvest/build/m2/report.md" 2>/dev/null)" = evidence ] && ok "--harvest brings back ignored outputs" || no "harvest"
t=$(cat "$S/out/harvest/build/m2/seen-task" 2>/dev/null)
echo "$t" | grep -q "/h2ws\..*/repo/Docs/p.md" && ! echo "$t" | grep -q "Work in $R;" && ok "task paths point at the copy" || no "task rewrite: $t"
cp -r "$R" "$S/r2"; (cd "$S/r2" && git apply "$S/out/changes.patch") && [ "$(tail -1 "$S/r2/a.txt")" = three ] && ok "the patch applies to the repo" || no "patch apply"
ls -d /tmp/h2ws.* 2>/dev/null | while read w; do [ -f "$w/seen-task" ] && echo leak; done | grep -q leak && no "workspace left behind" || ok "workspace removed"
H2RUN=$S/h2run "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/out2" --wip --ref HEAD~0^ >/dev/null 2>&1; [ $? = 10 ] && ok "--wip with another ref is refused" || no "--wip ref"
H2RUN=$S/h2run H2_BWRAP=$S/nobwrap "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/out3" >/dev/null 2>"$S/err3"; rc=$?
[ $rc = 10 ] && grep -q "sandbox does not hold" "$S/err3" && ! ls "$HOME"/.h2dispatch-probe-* >/dev/null 2>&1 && [ "$before" = "$(snap)" ] \
  && ok "a sandbox that does not hold stops the run" || no "no-sandbox run (rc=$rc)"
if command -v systemd-run >/dev/null && systemd-run --user --quiet --wait true 2>/dev/null; then
  H2RUN=$S/h2run H2_BWRAP=$S/busbwrap "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/out4" >/dev/null 2>"$S/err4"; rc=$?
  [ $rc = 10 ] && grep -q "sandbox does not hold" "$S/err4" && ok "an open user bus stops the run" || no "open user bus (rc=$rc)"
else
  echo "SKIP an open user bus stops the run (no systemd user manager here)"
fi
# --vm changes nothing in the sandbox: each hole, one at a time, still stops the run, with --vm too,
# before the broker starts (no h2vm directory, h2run never runs)
cat > "$S/holebwrap" <<'HB'
#!/bin/sh
n=$#; i=0
while [ $i -lt $n ]; do
  a=$1; shift; i=$((i+1))
  case $HOLE:$a in
    write:--ro-bind) b=$1; c=$2; shift 2; i=$((i+2)); if [ "$b" = / ]; then set -- "$@" --bind / /; else set -- "$@" --ro-bind "$b" "$c"; fi ;;
    bus:--tmpfs|cred:--tmpfs) b=$1; shift; i=$((i+1)); case $HOLE:$b in bus:/run/user/*|cred:*/.config/opencode) ;; *) set -- "$@" --tmpfs "$b";; esac ;;
    bus:--ro-bind) b=$1; c=$2; shift 2; i=$((i+2)); [ "$c" = /run/dbus/system_bus_socket ] || set -- "$@" --ro-bind "$b" "$c" ;;
    *) set -- "$@" "$a" ;;
  esac
done
exec bwrap "$@"
HB
chmod +x "$S/holebwrap"
vmd() { ls -d "${TMPDIR:-/tmp}"/h2vm.* 2>/dev/null | sort; }
for hole in write bus cred; do
  case $hole in
    bus) command -v systemd-run >/dev/null && systemd-run --user --quiet --wait true 2>/dev/null || { echo "SKIP $hole hole (no systemd user manager here)"; continue; } ;;
    cred) [ -e "$HOME/.config/opencode/service.json" ] || { echo "SKIP $hole hole (no ~/.config/opencode/service.json here)"; continue; } ;;
  esac
  for vmopt in "" "--vm l0025"; do
    v0=$(vmd); rm -rf "$S/oh"
    # shellcheck disable=SC2086 # $vmopt is empty or two words
    HOLE=$hole H2RUN=$S/h2run H2_BWRAP=$S/holebwrap "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/oh" $vmopt >/dev/null 2>"$S/errh"; rc=$?
    [ $rc = 10 ] && grep -q "sandbox does not hold" "$S/errh" && [ ! -e "$S/oh/h2run.log" ] && [ "$v0" = "$(vmd)" ] \
      && ! ls "$HOME"/.h2dispatch-probe-* >/dev/null 2>&1 && [ ! -e "$R/.h2probe" ] \
      && ok "a $hole hole stops the run${vmopt:+ (with $vmopt)}" || no "$hole hole${vmopt:+ with $vmopt} (rc=$rc): $(cat "$S/errh")"
  done
done
# an AROS project (.aros-project): the record-search plugin is there before the server starts
[ ! -s "$S/out/harvest/build/m2/plugins" ] && ok "no plugin outside an AROS project" || no "a plugin outside an AROS project"
A=$S/home/.agents/skills/aros-architecture; mkdir -p "$A/opencode" "$S/atree/skills"
printf '#!/bin/sh\nexit 0\n' > "$A/aros_gate.sh"; chmod +x "$A/aros_gate.sh"; printf '// plugin\n' | tee "$A/opencode/aros-guard.js" > "$A/opencode/aros-memory.js"
cp -r "$A" "$S/atree/skills/"; cp "$S/tree/systemprompt.md" "$S/atree/"
cp -r "$R" "$S/arepo"; printf 'name = t\n' > "$S/arepo/.aros-project"
HOME=$S/home H2_ARCHGUARD_INSTALL=$A/aros_gate.sh H2RUN=$S/h2run "$D" --repo "$S/arepo" --tree "$S/atree" --task "$S/task.md" \
  --out "$S/out5" --wip --copy Docs --harvest build/m2 >/dev/null 2>"$S/err5"; rc=$?
[ $rc = 0 ] && [ "$(sort "$S/out5/harvest/build/m2/plugins" 2>/dev/null | tr '\n' ' ')" = "aros-guard.js aros-memory.js " ] \
  && ok "an AROS run has the record search and the command guard when the server starts" || no "AROS plugin (rc=$rc): $(cat "$S/err5")"
rm "$A/opencode/aros-guard.js"; rm -rf "$S/atree/skills/aros-architecture"; cp -r "$A" "$S/atree/skills/"
HOME=$S/home H2_ARCHGUARD_INSTALL=$A/aros_gate.sh H2RUN=$S/h2run "$D" --repo "$S/arepo" --tree "$S/atree" --task "$S/task.md" \
  --out "$S/out6" >/dev/null 2>"$S/err6"; rc=$?
[ $rc != 0 ] && grep -q "cannot install the AROS plugins" "$S/err6" \
  && ok "an AROS run without the command guard does not start" || no "missing guard (rc=$rc): $(cat "$S/err6")"
# without --vm nothing of it appears
[ ! -e "$S/out/vm" ] && [ ! -e "$S/out/vm-broker.log" ] && ! grep -q 'vm' "$S/out/status.txt" && ! grep -q 'VM boots' "$S/out/task.txt" \
  && ok "without --vm there is no broker" || no "a --vm trace without --vm"
rm -rf "$S"
echo "h2dispatch: $fails failure(s)"; [ $fails = 0 ]
