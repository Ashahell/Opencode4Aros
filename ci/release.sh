#!/bin/sh
# Build, package and sign an AROS release, and (only with --publish) put it on GitHub Releases.
#   ci/release.sh VERSION [CHANNEL] [--publish]     build + test + package + sign (CHANNEL: dev)
#   ci/release.sh promote VERSION CHANNEL [--publish]   sign the same archives for another channel
#
# VERSION must equal OC_APP_VERSION in app/oc_version.h. Output in build/dist:
#   OpenCode-<V>-<target>.lha            one per target: aros-x86_64 (make aros, the QEMU lane's
#                                        ABI v1 image) and aros-x86_64-dell (make aros-dell)
#   feed-<channel>/<target>.json         signed with ~/.config/opencode-aros/release-ed25519.key
#   OpenCode-<V>-src.tar.gz              git archive of HEAD, for the AROS contrib recipe
# Release notes: dist/notes/<V>.md when it exists.
# On GitHub (--publish, needs gh): the archives go to release v<V>, the feeds to release
# feed-<channel> (replaced); the app reads
#   https://github.com/Ashahell/Opencode4Aros/releases/download/feed-<channel>/<target>.json
set -eu
cd "$(dirname "$0")/.."
REPO=Ashahell/Opencode4Aros
DL=https://github.com/$REPO/releases/download
TARGETS="aros-x86_64 aros-x86_64-dell"
PY=python3
R=tools/release/ocrelease.py

promote=0
[ "${1:-}" = promote ] && { promote=1; shift; }
V=${1:?usage: ci/release.sh [promote] VERSION [CHANNEL] [--publish]}
CH=dev; publish=0
shift
for a in "$@"; do case $a in --publish) publish=1 ;; -*) echo "unknown option $a"; exit 1 ;; *) CH=$a ;; esac; done
case $CH in stable|beta|dev) ;; *) echo "channel must be stable, beta or dev"; exit 1 ;; esac

have=$(sed -n 's/^#define OC_APP_VERSION "\(.*\)"/\1/p' app/oc_version.h)
[ "$have" = "$V" ] || { echo "app/oc_version.h says $have, not $V"; exit 1; }
HMIN=$(sed -n 's/^#define OC_HOST_MIN "\(.*\)"/\1/p' app/oc_version.h)
HMAX=$(sed -n 's/^#define OC_HOST_MAX "\(.*\)"/\1/p' app/oc_version.h)
PUB=$($PY -c 'import re,sys; print("".join(re.findall(r"0x([0-9a-f]{2})", open("app/update_key.h").read())))')
[ "$PUB" = "$($PY $R pubkey)" ] || { echo "app/update_key.h does not match the release key"; exit 1; }
UP=$(git -C upstream describe --tags --exact-match 2>/dev/null || echo "")
mkdir -p build/dist

if [ $promote = 0 ]; then
  [ -z "$(git status --porcelain)" ] || echo "note: the working tree has uncommitted changes"
  make test >build/dist/test.log 2>&1 || { tail -20 build/dist/test.log; echo "FAIL make test"; exit 1; }
  for m in aros aros-dell; do
    make $m >build/dist/$m.log 2>&1 || { tail -20 build/dist/$m.log; echo "FAIL make $m"; exit 1; }
    grep '^PASS gates' build/dist/$m.log
  done
  # the source for the AROS contrib recipe (dist/contrib): the committed tree, without submodules
  rm -f "build/dist/OpenCode-$V-src.tar.gz"
  git archive --prefix="OpenCode-$V/" -o "build/dist/OpenCode-$V-src.tar.gz" HEAD
  for t in $TARGETS; do
    case $t in aros-x86_64) A=build/aros ;; aros-x86_64-dell) A=build/aros-dell ;; esac
    rm -f "build/dist/OpenCode-$V-$t.lha"
    $PY $R package $A/app "build/dist/OpenCode-$V-$t.lha"
  done
fi

NOTES=dist/notes/$V.md
NOTEARG=; [ -f "$NOTES" ] && NOTEARG="--notes $NOTES"
mkdir -p "build/dist/feed-$CH"
for t in $TARGETS; do
  a=build/dist/OpenCode-$V-$t.lha
  [ -f "$a" ] || { echo "missing $a (build it first: ci/release.sh $V)"; exit 1; }
  $PY $R feed --channel "$CH" --target "$t" --version "$V" --upstream-version "${UP#v}" \
    --host-min "$HMIN" --host-max "$HMAX" \
    --url "$DL/v$V/OpenCode-$V-$t.lha" --archive "$a" $NOTEARG \
    -o "build/dist/feed-$CH/$t.json"
  $PY $R verify "build/dist/feed-$CH/$t.json" --pub "$PUB" --archive "$a"
done

if [ $publish = 1 ]; then
  HEAD=$(git rev-parse HEAD)
  [ -n "$(git branch -r --contains "$HEAD")" ] || { echo "push $HEAD first: the release tag points at it"; exit 1; }
  pre=--prerelease; [ "$CH" = stable ] && pre=
  NF=$NOTES; [ -f "$NF" ] || { NF=build/dist/notes-$V.md; echo "OpenCode for AROS $V" >"$NF"; }
  gh release view "v$V" -R $REPO >/dev/null 2>&1 ||
    gh release create "v$V" -R $REPO --target "$HEAD" $pre --title "OpenCode for AROS $V" \
      --notes-file "$NF" >/dev/null
  for t in $TARGETS; do gh release upload "v$V" -R $REPO --clobber "build/dist/OpenCode-$V-$t.lha"; done
  [ ! -f "build/dist/OpenCode-$V-src.tar.gz" ] || gh release upload "v$V" -R $REPO --clobber "build/dist/OpenCode-$V-src.tar.gz"
  gh release view "feed-$CH" -R $REPO >/dev/null 2>&1 ||
    gh release create "feed-$CH" -R $REPO --target "$HEAD" --prerelease --title "Update feed: $CH" \
      --notes "Signed update feed for the $CH channel; read by OpenCode and OCUpdate." >/dev/null
  for t in $TARGETS; do gh release upload "feed-$CH" -R $REPO --clobber "build/dist/feed-$CH/$t.json"; done
  echo "PASS release $V published on the $CH channel"
else
  echo "PASS release $V signed for the $CH channel in build/dist (not published; add --publish)"
fi
