#!/bin/sh
# Aminet / AROS Archives packages for a stable release, from the builds ci/release.sh made.
#   ci/aminet.sh VERSION
# Output, one pair per target, in build/dist/aminet:
#   OpenCode-<V>-<target>.lha     the OpenCode drawer (-lh5-) with OpenCode.readme inside
#   OpenCode-<V>-<target>.readme  the same readme, uploaded beside the archive
# The readme comes from dist/aminet/OpenCode.readme.in. Its Uploader line is $OC_UPLOADER (the
# uploader's name and address); without it the line says so and the script warns. Nothing is
# uploaded.
set -eu
cd "$(dirname "$0")/.."
V=${1:?usage: ci/aminet.sh VERSION}
PY=python3
have=$(sed -n 's/^#define OC_APP_VERSION "\(.*\)"/\1/p' app/oc_version.h)
[ "$have" = "$V" ] || { echo "app/oc_version.h says $have, not $V"; exit 1; }
HMIN=$(sed -n 's/^#define OC_HOST_MIN "\(.*\)"/\1/p' app/oc_version.h)
HMAX=$(sed -n 's/^#define OC_HOST_MAX "\(.*\)"/\1/p' app/oc_version.h)
UP=$(git -C upstream describe --tags --exact-match 2>/dev/null || echo unknown)
UPL=${OC_UPLOADER:-"(set OC_UPLOADER to your name and address)"}
[ -n "${OC_UPLOADER:-}" ] || echo "note: OC_UPLOADER is not set; fill in the Uploader line before uploading"
O=build/dist/aminet
mkdir -p $O
for t in aros-x86_64 aros-x86_64-dell; do
  case $t in
    aros-x86_64) A=build/aros/app; AR="AROS x86-64 ABI v1 (struct Task with tc_SpinLock)" ;;
    aros-x86_64-dell) A=build/aros-dell/app; AR="AROS x86-64 master with the SMP kernel (struct Task without tc_SpinLock)" ;;
  esac
  [ -f "build/dist/OpenCode-$V-$t.lha" ] || { echo "missing build/dist/OpenCode-$V-$t.lha: run ci/release.sh $V first"; exit 1; }
  R=$O/OpenCode-$V-$t.readme
  sed -e "s|@VERSION@|$V|g" -e "s|@UPLOADER@|$UPL|g" -e "s|@AROS@|$AR|g" -e "s|@HOSTMIN@|$HMIN|g" \
      -e "s|@HOSTMAX@|$HMAX|g" -e "s|@UPSTREAM@|${UP#v}|g" dist/aminet/OpenCode.readme.in >"$R"
  S=build/dist/aminet/stage
  rm -rf build/dist/aminet/stage
  mkdir -p "$S"
  cp -a "$A/." "$S/"
  cp "$R" "$S/OpenCode.readme"
  rm -f "$O/OpenCode-$V-$t.lha"
  $PY tools/lha/mklha.py "$O/OpenCode-$V-$t.lha" --root OpenCode --lh5 --tree "$S"
  rm -rf build/dist/aminet/stage
done
echo "PASS aminet $V: packages in $O (not uploaded)"
