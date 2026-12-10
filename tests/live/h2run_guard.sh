#!/bin/sh
# h2run_guard.sh H2RUN BASE - h2run's install guard against a live server (run it through
# with-server.sh). No model is needed: each case checks the workspace, not the answer.
H=$1; B=$2; fails=0
T=$(mktemp -d /tmp/h2g-tree.XXXXXX); printf 'Reply with OK.\n' > "$T/systemprompt.md"
ok() { echo "PASS $1"; }
no() { echo "FAIL $1"; fails=$((fails+1)); }
run() { "$H" "$B" pw "$T" "$@" >/dev/null 2>"$T/err"; }

# A: an AGENTS.md with other content is a collision: exit 10, nothing written
W=$(mktemp -d /tmp/h2g-a.XXXXXX); printf 'the repo own\n' > "$W/AGENTS.md"
run "$W" "say ok" secs=3; rc=$?
[ $rc = 10 ] && grep -q "AGENTS.md exists with other content" "$T/err" && ok "A collision refused (rc=$rc)" || no "A collision refused (rc=$rc)"
[ "$(cat "$W/AGENTS.md")" = "the repo own" ] && [ "$(ls -A "$W")" = "AGENTS.md" ] && ok "A nothing written" || no "A nothing written: $(ls -A "$W")"

# B: a directory inside a git project (not its root) is refused
G=$(mktemp -d /tmp/h2g-b.XXXXXX); git -C "$G" init -q; mkdir "$G/sub"
run "$G/sub" "say ok" secs=3; rc=$?
[ $rc = 10 ] && grep -q "inside the project" "$T/err" && [ -z "$(ls -A "$G/sub")" ] && ok "B inside a project refused" || no "B inside a project refused (rc=$rc)"

# C: a clean install is removed after the run; a file that was there stays
W2=$(mktemp -d /tmp/h2g-c.XXXXXX); printf 'mine\n' > "$W2/keep.txt"
run "$W2" "say ok" secs=3
[ "$(ls -A "$W2")" = "keep.txt" ] && [ "$(cat "$W2/keep.txt")" = "mine" ] && ok "C cleanup leaves only what was there" || no "C cleanup: $(ls -A "$W2")"

# D: keep=1 leaves the install, fenced to the workspace
W3=$(mktemp -d /tmp/h2g-d.XXXXXX)
run "$W3" "say ok" secs=3 keep=1
[ -f "$W3/AGENTS.md" ] && grep -q '"external_directory"' "$W3/opencode.json" && grep -q "\"$W3/\*\*\": \"allow\"" "$W3/opencode.json" \
  && ok "D keep=1 leaves the fenced install" || no "D keep=1: $(ls -A "$W3")"

# E: an identical existing file is not a collision and is not removed
W4=$(mktemp -d /tmp/h2g-e.XXXXXX); cp "$W3/AGENTS.md" "$W4/AGENTS.md"
run "$W4" "say ok" secs=3
[ "$(ls -A "$W4")" = "AGENTS.md" ] && ok "E identical file kept, the rest removed" || no "E: $(ls -A "$W4")"

rm -rf "$T" "$W" "$G" "$W2" "$W3" "$W4"
echo "h2run guard: $fails failure(s)"; [ $fails = 0 ]
