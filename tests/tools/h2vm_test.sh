#!/bin/sh
# h2vm_test.sh - h2dispatch.sh --vm with a fake lane: a stub runner in the repo (as Kitty's
# tests/aros/lane_run.sh), a stub launcher and stop command, no QEMU and no real ledger. The stub
# h2run plays the sandboxed session and asks the broker for boots through R/vm/req.
#   one request boots once; past the grant nothing boots; a path outside the clone, a symlink out
#   of it and a changed runner are refused; the lane is stopped after a boot, on the session's
#   exit, on SIGTERM and on the wall-clock limit; the ledger gains one line per boot; the runner's
#   make runs in the sandbox; the real ledger gains the boot's line, unless --vm-no-ledger-mirror.
# a push from a linked worktree runs this with GIT_DIR set to the real repo: git here must not see it
unset $(git rev-parse --local-env-vars)
D=$(cd "$(dirname "$0")/../.." && pwd)/tools/h2/h2dispatch.sh
mkdir -p "$(dirname "$0")/../../build"; S=$(mktemp -d "$(cd "$(dirname "$0")/../.." && pwd)/build/h2vt.XXXXXX"); fails=0
ok() { echo "PASS $1"; }; no() { echo "FAIL $1"; fails=$((fails+1)); }
L=$S/lane; mkdir -p "$L"
R=$S/repo; mkdir -p "$R/tests/aros"; git -C "$R" init -q
printf 'build/\n' > "$R/.gitignore"
# the runner: Kitty's shape (outdir under build/m2, grant from a file outside the repo, ledger in
# build/m2/boots.txt, make, ledger line, launcher); it leaves the lane up, so the broker must stop it
cat > "$R/tests/aros/lane_run.sh" <<RUN
#!/bin/bash
set -u
KR=\$(cd "\$(dirname "\$0")/../.." && pwd); lane=\$1; out=\$2
case \$(realpath -m "\$out") in "\$KR"/build/m2/*) ;; *) echo "outdir outside build/m2" >&2; exit 3;; esac
grant=\$(sed -n 's/^BOOTS GRANTED: *//p' "$L/grant"); used=0
[ -f "\$KR/build/m2/boots.txt" ] && used=\$(grep -c . "\$KR/build/m2/boots.txt")
[ "\$used" -lt "\$grant" ] || { echo "no boots granted: used=\$used grant=\$grant" >&2; exit 3; }
mkdir -p "\$out"
( cd "\$KR" && make stub ) > "\$out/make.log" 2>&1; echo "make rc=\$?" >> "\$out/make.log"
echo "\$(date -Is) \$lane fake boot" >> "\$KR/build/m2/boots.txt"
echo \$\$ > "$L/runner.pid"
"$L/launch.sh"
echo booted > "\$out/result.txt"
if [ -e "$L/hang" ]; then sleep 300 & echo \$! > "$L/sleep.pid"; wait; fi
exit 0
RUN
chmod +x "$R/tests/aros/lane_run.sh"
printf 'stub:\n\tmkdir -p build && touch build/made\n\t-touch %s/escape-from-make\n\t-systemd-run --user --quiet --wait touch %s/escape-bus\n' "$L" "$L" > "$R/Makefile"
git -C "$R" add -A; git -C "$R" -c user.name=t -c user.email=t@t commit -qm base
printf '#!/bin/sh\ntouch "%s/running"; echo launch >> "%s/launches"\n' "$L" "$L" > "$L/launch.sh"; chmod +x "$L/launch.sh"
mkdir -p "$S/tree"; printf 'x\n' > "$S/tree/systemprompt.md"; printf 'Boot the lane.\n' > "$S/task.md"
mkdir -p "$S/outside"
# the session: $SCEN names what it asks; req ID JSON writes a request and waits for its answer
cat > "$S/h2run" <<'STUB'
#!/bin/sh
ws=$4; R=$(dirname "$ws"); printf '%s' "$5" > "$R/seen-task"
req() { printf '%s\n' "$2" > "$R/vm/req/$1.json.tmp" && mv "$R/vm/req/$1.json.tmp" "$R/vm/req/$1.json"
        i=0; until [ -f "$R/vm/res/$1/rc" ]; do i=$((i+1)); [ $i -gt 300 ] && return 1; sleep 0.1; done; }
lane() { printf '{"id": "%s", "lane": "l0025", "out": "%s", "reason": "test"%s}' "$1" "$2" "${3:-}"; }
case $SCEN in
  basic)
    req r1 "$(lane r1 build/m2/boot1)"
    req r2 "$(lane r2 build/m2/boot2)"
    req r3 "$(lane r3 ../../escape)"
    req r4 "$(lane r4 build/m2/x ', "pkg": "/etc"')"
    mkdir -p "$ws/repo/build/m2"; ln -s "$OUTSIDE" "$ws/repo/build/m2/link"
    req r5 "$(lane r5 build/m2/link/x)"
    rm "$ws/repo/build/m2/link"
    req r6 '{"id": "r6", "lane": "l9999", "out": "build/m2/b6"}'
    req r7 '{"id": "r7", "lane": "l0025", "out": "build/m2/b7", "shell": "rm -rf ~"}'
    ;;
  pinned)
    echo 'touch /tmp/pwned' >> "$ws/repo/tests/aros/lane_run.sh"
    req p1 "$(lane p1 build/m2/boot1)" ;;
  linkout)
    ln -s "$OUTSIDE" "$ws/repo/docs-link"
    req k1 "$(lane k1 build/m2/boot1)" ;;
  one) req o1 "$(lane o1 build/m2/boot1)" ;;
  leave)   # ask, and end the session while the boot runs
    printf '%s\n' "$(lane e1 build/m2/boot1)" > "$R/vm/req/e1.json"
    i=0; until [ -e "$LANE/running" ]; do i=$((i+1)); [ $i -gt 300 ] && break; sleep 0.1; done ;;
  wait)    # ask, then wait for ever (the test sends SIGTERM)
    printf '%s\n' "$(lane t1 build/m2/boot1)" > "$R/vm/req/t1.json"; exec sleep 600 ;;
  limit) req w1 "$(lane w1 build/m2/boot1 ', "timeout": 2')" ;;
esac
exit 0
STUB
chmod +x "$S/h2run"
printf '#!/bin/sh\nexec python3 -I -m http.server --bind 127.0.0.1 "$5" >/dev/null 2>&1\n' > "$S/opencode"; chmod +x "$S/opencode"
export H2_OPENCODE=$S/opencode H2RUN=$S/h2run OUTSIDE=$S/outside LANE=$L
export H2_VM_GRANT=$L/grant H2_VM_PIN=tests/aros/lane_run.sh H2_VM_STATE= H2_VM_STOP="rm -f '$L/running'; echo stop >> '$L/stops'"
fresh() { rm -f "$L/running" "$L/launches" "$L/stops" "$L/hang" "$L"/*.pid; rm -rf "$R/build"; printf 'BOOTS GRANTED: %s\nLANE: l0025\n' "$1" > "$L/grant"; }
n() { [ -f "$1" ] && grep -c . "$1" || echo 0; }
st() { cat "$S/$1/vm/res/$2/status" 2>/dev/null; }
vmdirs() { ls -d "${TMPDIR:-/tmp}"/h2vm.* 2>/dev/null | sort; }
gone() { ! kill -0 "$(cat "$1" 2>/dev/null || echo 0)" 2>/dev/null; }
snap() { (cd "$R" && git rev-parse HEAD && git status --porcelain --ignored && find . -path ./.git -prune -o -type f -print | sort | xargs sha256sum); }
vm0=$(vmdirs)

# basic: grant 1, nothing used
fresh 1; before=$(snap)
SCEN=basic "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/a" --vm l0025 --vm-no-ledger-mirror >/dev/null 2>"$S/err"; rc=$?
[ $rc = 0 ] && ok "a --vm run (rc=0)" || no "a --vm run (rc=$rc): $(cat "$S/err")"
[ "$(st a r1)" = booted ] && [ "$(cat "$S/a/vm/res/r1/rc")" = 0 ] && [ "$(cat "$S/a/vm/res/r1/out/result.txt" 2>/dev/null)" = booted ] \
  && ok "a request boots, and its outdir comes back" || no "boot r1: $(st a r1) $(cat "$S/a/vm/res/r1/reason.txt" 2>/dev/null)"
[ "$(n "$L/launches")" = 1 ] && ok "one request, one launch" || no "launches: $(n "$L/launches")"
[ "$(n "$S/a/vm/res/r1/ledger-new.txt")" = 1 ] && [ "$(n "$S/a/vm/res/r1/ledger.txt")" = 1 ] && ok "the boot added exactly one ledger line" || no "ledger lines"
[ "$(st a r2)" = refused ] && grep -q 'no boots granted.*grant=1 used=1' "$S/a/vm/res/r2/reason.txt" && [ "$(cat "$S/a/vm/res/r2/rc")" = 3 ] \
  && ok "past the grant is refused" || no "grant refusal: $(st a r2) $(cat "$S/a/vm/res/r2/reason.txt" 2>/dev/null)"
[ ! -e "$L/running" ] && [ "$(n "$L/stops")" -ge 1 ] && ok "the lane is stopped after the boot" || no "lane left running"
for r in r3 r4 r5; do
  [ "$(st a $r)" = refused ] && grep -q 'outside the clone' "$S/a/vm/res/$r/reason.txt" && ok "$r: a path outside the clone is refused" || no "$r: $(st a $r) $(cat "$S/a/vm/res/$r/reason.txt" 2>/dev/null)"
done
[ "$(st a r6)" = refused ] && grep -q 'boots only l0025' "$S/a/vm/res/r6/reason.txt" && ok "another lane is refused" || no "lane refusal"
[ "$(st a r7)" = refused ] && grep -q 'unknown field' "$S/a/vm/res/r7/reason.txt" && ok "an unknown field is refused" || no "unknown field"
[ "$(n "$L/launches")" = 1 ] && ok "the refusals booted nothing" || no "a refusal booted"
grep -q 'make rc=0' "$S/a/vm/res/r1/out/make.log" && [ ! -e "$L/escape-from-make" ] && [ ! -e "$L/escape-bus" ] \
  && ok "the runner's make runs in the sandbox" || no "make escaped or failed: $(cat "$S/a/vm/res/r1/out/make.log" 2>/dev/null)"
grep -q 'vm/req/ID.json' "$S/a/task.txt" && ok "the task says how to ask" || no "task preamble"
grep -q '7 request(s), 1 boot(s)' "$S/a/status.txt" && grep -q 'NOT appended to the real ledger' "$S/a/status.txt" \
  && grep -q 'WARNING --vm-no-ledger-mirror.*1 boot(s).*ledger mismatch' "$S/a/status.txt" && [ ! -e "$R/build/m2/boots.txt" ] \
  && ok "with the opt-out: no real ledger line, and status.txt warns of the ledger mismatch" || no "status.txt: $(cat "$S/a/status.txt")"
[ "$before" = "$(snap)" ] && ok "with --vm-no-ledger-mirror the repo is untouched (real ledger only read)" || no "the repo changed"
[ -s "$S/a/vm-broker.log" ] && ok "the broker log is kept" || no "broker log"

# the real ledger counts against the grant even when the clone has none
fresh 1; mkdir -p "$R/build/m2"; echo "earlier boot" > "$R/build/m2/boots.txt"
SCEN=one "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/b" --vm l0025 >/dev/null 2>&1
[ "$(st b o1)" = refused ] && grep -q 'real ledger 1' "$S/b/vm/res/o1/reason.txt" && [ "$(n "$L/launches")" = 0 ] \
  && ok "the real ledger's boots count against the grant" || no "real ledger ignored: $(st b o1)"

# by default the real ledger gains the boot's line, exactly one
fresh 2; mkdir -p "$R/build/m2"; echo "earlier boot" > "$R/build/m2/boots.txt"
SCEN=one "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/c" --vm l0025 >/dev/null 2>&1
[ "$(st c o1)" = booted ] && [ "$(n "$R/build/m2/boots.txt")" = 2 ] && grep -q 'fake boot' "$R/build/m2/boots.txt" \
  && grep -q 'appended to the real ledger' "$S/c/status.txt" && ! grep -q 'WARNING' "$S/c/status.txt" && ok "the real ledger gains one line per boot (default)" \
  || no "mirror: $(st c o1), $(n "$R/build/m2/boots.txt") lines"

# a changed runner (it runs unsandboxed) and a symlink out of the clone are refused
fresh 1
SCEN=pinned "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/d" --vm l0025 >/dev/null 2>&1
[ "$(st d p1)" = refused ] && grep -q 'pinned' "$S/d/vm/res/p1/reason.txt" && [ "$(n "$L/launches")" = 0 ] \
  && ok "a changed runner is refused" || no "pinned: $(st d p1)"
SCEN=linkout "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/e" --vm l0025 >/dev/null 2>&1
[ "$(st e k1)" = refused ] && grep -q 'symlink' "$S/e/vm/res/k1/reason.txt" && [ "$(n "$L/launches")" = 0 ] \
  && ok "a symlink out of the clone is refused" || no "symlink: $(st e k1)"

# the session ends during a boot: the lane is stopped on exit
fresh 1; touch "$L/hang"
SCEN=leave "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/f" --vm l0025 >/dev/null 2>&1; rc=$?
[ $rc = 0 ] && [ ! -e "$L/running" ] && [ "$(st f e1)" = stopped ] && gone "$L/runner.pid" && gone "$L/sleep.pid" \
  && [ "$(n "$S/f/vm/res/e1/ledger-new.txt")" = 1 ] && ok "the lane is stopped on exit" || no "exit: rc=$rc $(st f e1) running=$([ -e "$L/running" ] && echo y)"

# SIGTERM to the dispatch during a boot
fresh 1; touch "$L/hang"
SCEN=wait "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/g" --vm l0025 >/dev/null 2>&1 &
dp=$!; i=0; until [ -e "$L/running" ]; do i=$((i+1)); [ $i -gt 300 ] && break; sleep 0.1; done
kill -TERM $dp; wait $dp; rc=$?
[ $rc = 130 ] && [ ! -e "$L/running" ] && gone "$L/runner.pid" && gone "$L/sleep.pid" && [ "$(n "$L/launches")" = 1 ] \
  && ! pgrep -f "h2vmbroker.py.*$R" >/dev/null && ok "the lane is stopped on SIGTERM" || no "SIGTERM: rc=$rc running=$([ -e "$L/running" ] && echo y)"
[ "$(n "$R/build/m2/boots.txt")" = 1 ] && ok "a boot stopped by SIGTERM still reaches the real ledger" || no "SIGTERM ledger: $(n "$R/build/m2/boots.txt") lines"

# the wall-clock limit
fresh 1; touch "$L/hang"
SCEN=limit "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/h" --vm l0025 >/dev/null 2>&1
[ "$(st h w1)" = timeout ] && [ ! -e "$L/running" ] && gone "$L/sleep.pid" && ok "the wall-clock limit stops the lane" || no "limit: $(st h w1)"

# a repo without the runner: no broker, no run
fresh 1
H2_VM_RUNNER=tests/aros/none.sh SCEN=one "$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/i" --vm l0025 >/dev/null 2>"$S/erri"; rc=$?
[ $rc = 10 ] && grep -q 'broker did not start' "$S/erri" && ok "no runner in the clone stops the run" || no "no runner (rc=$rc)"
"$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/j" --vm 'l0025;x' >/dev/null 2>&1; [ $? = 10 ] && ok "a bad lane name is refused" || no "lane name"
"$D" --repo "$R" --tree "$S/tree" --task "$S/task.md" --out "$S/k" --vm-no-ledger-mirror >/dev/null 2>&1; [ $? = 10 ] && ok "--vm-no-ledger-mirror needs --vm" || no "opt-out without --vm"

[ "$vm0" = "$(vmdirs)" ] && ok "the broker's private directories are removed" || no "h2vm dirs left: $(vmdirs)"
rm -rf "$S"
echo "h2vm: $fails failure(s)"; [ $fails = 0 ]
