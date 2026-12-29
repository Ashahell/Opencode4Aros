#!/bin/sh
# Follow a new upstream OpenCode tag (PLAN.md section 5, wiki/port/upstream-tracking.md).
#   ci/upstream.sh                      pinned tag and the newest upstream tag (exit 0: a newer one, 5: none)
#   ci/upstream.sh TAG|latest --check   fetch TAG, API diff and a generated-code diff; changes nothing
#   ci/upstream.sh TAG|latest [--release]
#       fetch TAG, API diff (stop when a bound operation or event broke, unless reviewed.txt has it), move the upstream
#       submodule to TAG, make gen, gen-check, test (with the fuzz corpus), fuzz (FUZZ_SECS, default
#       60 s per target), test-live, aros, aros-dell. --release also
#       raises the patch version in app/oc_version.h, writes dist/notes/<V>.md and signs a dev
#       release in build/dist (ci/release.sh). Nothing is committed or published: the script ends
#       with the commands for that.
# Reports and logs: build/upstream/ (apidiff-<TAG>.md, gen.diff, *.log).
set -eu
cd "$(dirname "$0")/.."
U=upstream
W=build/upstream
PY=python3
mkdir -p $W

cur=$(git -C $U describe --tags --exact-match 2>/dev/null || git -C $U rev-parse --short HEAD)
latest=$(git -C $U ls-remote --tags --refs origin 'v*' | sed 's|.*refs/tags/||' |
         grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)
if [ $# = 0 ]; then
  echo "pinned $cur, newest upstream $latest"
  [ "$cur" = "$latest" ] && exit 5
  exit 0
fi

TAG=$1; shift
[ "$TAG" = latest ] && TAG=$latest
mode=update
for a in "$@"; do case $a in --check) mode=check ;; --release) mode=release ;; *) echo "unknown option $a"; exit 1 ;; esac; done
[ "$TAG" != "$cur" ] || { echo "upstream is already at $TAG"; exit 5; }
case $TAG in v[0-9]*) ;; *) echo "TAG must look like v2.4.4"; exit 1 ;; esac

step() { echo "== $*"; }
run() {   # run NAME CMD...: log to $W/NAME.log, show the PASS/FAIL lines
  n=$1; shift
  if "$@" >$W/$n.log 2>&1; then grep -E '^(PASS|FAIL)' $W/$n.log || true
  else tail -20 $W/$n.log; echo "FAIL $n (log: $W/$n.log)"; fail; fi
}
fail() {
  echo "upstream stays changed for a look; to go back: git -C $U checkout -q $cur && make gen"
  exit 1
}

step "fetch $TAG"
git -C $U rev-parse -q --verify "refs/tags/$TAG" >/dev/null ||
  git -C $U fetch -q origin "refs/tags/$TAG:refs/tags/$TAG"
git -C $U show "HEAD:packages/protocol/openapi.json" >$W/old.json
git -C $U show "$TAG:packages/protocol/openapi.json" >$W/new.json

step "API diff $cur -> $TAG"
set +e
$PY tools/apidiff/apidiff.py $W/old.json $W/new.json --bound tools/apidiff/bound.txt \
  --reviewed tools/apidiff/reviewed.txt --to "$TAG" --md $W/apidiff-$TAG.md >$W/apidiff.log 2>&1
arc=$?
set -e
tail -5 $W/apidiff.log
if [ $arc = 1 ]; then
  echo "FAIL upstream $TAG breaks an operation or event the client uses; the build stays on $cur (report: $W/apidiff-$TAG.md)"
  echo "if a break is harmless for the client, add it with a reason to tools/apidiff/reviewed.txt"
  exit 1
fi
[ $arc = 0 ] || { echo "FAIL apidiff (log: $W/apidiff.log)"; exit 1; }

if [ $mode = check ]; then
  step "generated code for $TAG (not written)"
  rm -rf build/upstream/gen
  $PY tools/ocgen/ocgen.py $W/new.json --out build/upstream/gen --upstream-tag $TAG >$W/gen.log
  diff -r ocore/gen build/upstream/gen >$W/gen.diff || true
  echo "ocore/gen would change by $(grep -c '^[<>]' $W/gen.diff) line(s) (diff: $W/gen.diff)"
  echo "PASS upstream $TAG checked: nothing bound broke, apart from reviewed breaks (report: $W/apidiff-$TAG.md)"
  exit 0
fi

keep="$U ocore/gen"; [ $mode = release ] && keep="$keep app/oc_version.h"
[ -z "$(git status --porcelain -- $keep)" ] ||
  { echo "uncommitted changes in $keep; commit or undo them first"; exit 1; }

step "move upstream to $TAG"
git -C $U checkout -q "$TAG"
run gen make gen
git diff --stat -- ocore/gen | tail -1
run gen-check make gen-check
run test make test
run fuzz make fuzz FUZZ_SECS=${FUZZ_SECS:-60}
have=$(opencode --version 2>/dev/null | grep -o '[0-9][0-9.]*' | head -1)
[ "$have" = "${TAG#v}" ] || echo "note: opencode on PATH is $have, not $TAG; test-live runs against it"
run test-live make test-live

if [ $mode = release ]; then
  old=$(sed -n 's/^#define OC_APP_VERSION "\(.*\)"/\1/p' app/oc_version.h)
  V=$(echo "$old" | awk -F. '{ printf "%d.%d.%d", $1, $2, $3 + 1 }')
  step "version $old -> $V"
  sed -i "s/^#define OC_APP_VERSION \".*\"/#define OC_APP_VERSION \"$V\"/; s/^#define OC_APP_DATE \".*\"/#define OC_APP_DATE \"$(date +%d.%m.%Y)\"/" app/oc_version.h
  mkdir -p dist/notes
  {
    echo "OpenCode for AROS $V, built for OpenCode ${TAG#v} (was ${cur#v})."
    echo
    grep -E '^(- |\* )' $W/apidiff-$TAG.md | head -20 || true
  } >dist/notes/$V.md
  step "release $V (dev, not published)"
  run release ci/release.sh "$V" dev
  echo "next: review, commit and push, then: ci/release.sh $V dev --publish"
else
  run aros make aros
  run aros-dell make aros-dell
  echo "next: review and commit the upstream bump and ocore/gen"
fi
echo "PASS upstream $TAG: gen, tests and gates passed"
