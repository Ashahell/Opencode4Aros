#!/bin/sh
# Aminet / AROS Archives packages for a stable release, from the builds ci/release.sh made.
#   ci/aminet.sh VERSION
# Output, one pair per target, in build/dist/aminet:
#   <V>/OpenCode.lha, OpenCode.readme          aros-x86_64 (QEMU lane, ABI v1)
#   <V>/OpenCode-smp.lha, OpenCode-smp.readme  aros-x86_64-dell (SMP kernel)
# Each .lha is the OpenCode drawer (-lh5-) with the files of the signed release archive and
# OpenCode.readme; the .readme is uploaded beside it. Aminet keeps one name per package and
# replaces it on update, so the names carry no version (at most 30 characters).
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
O=build/dist/aminet/$V
mkdir -p $O
S=build/dist/aminet/stage
for t in aros-x86_64 aros-x86_64-dell; do
  case $t in aros-x86_64) N=OpenCode ;; aros-x86_64-dell) N=OpenCode-smp ;; esac
  REL=build/dist/OpenCode-$V-$t.lha
  [ -f "$REL" ] || { echo "missing $REL: run ci/release.sh $V first"; exit 1; }
  R=$O/$N.readme
  sed -e "s|@VERSION@|$V|g" -e "s|@UPLOADER@|$UPL|g" -e "s|@NAME@|$N|g" -e "s|@HOSTMIN@|$HMIN|g" \
      -e "s|@HOSTMAX@|$HMAX|g" -e "s|@UPSTREAM@|${UP#v}|g" dist/aminet/OpenCode.readme.in >"$R"
  # the same files as the signed release archive, plus the readme
  rm -rf build/dist/aminet/stage
  mkdir -p "$S"
  bsdtar -xf "$REL" -C "$S"
  cp "$R" "$S/OpenCode/OpenCode.readme"
  rm -f "$O/$N.lha"
  $PY tools/lha/mklha.py "$O/$N.lha" --root OpenCode --lh5 --tree "$S/OpenCode"
  rm -rf build/dist/aminet/stage
  # Aminet rules: names of at most 30 characters, Short: of at most 40, lines of at most 78
  $PY - "$R" "$O/$N.lha" <<'PYEOF'
import os, sys
r, a = sys.argv[1], sys.argv[2]
bad = [f"{os.path.basename(p)}: name longer than 30" for p in (r, a) if len(os.path.basename(p)) > 30]
text = open(r, 'rb').read()
if b'\r' in text: bad.append("CR in the readme")
lines = text.decode().split('\n')
if not lines[0].startswith('Short:'): bad.append("Short: is not the first line")
elif len(lines[0][6:].strip()) > 40: bad.append("Short: longer than 40")
bad += [f"line {i + 1} longer than 78" for i, l in enumerate(lines) if len(l) > 78]
for k in ('Uploader:', 'Type:', 'Architecture:'):
    if not any(l.startswith(k) for l in lines): bad.append(f"no {k}")
if bad: sys.exit("FAIL aminet readme " + r + ": " + "; ".join(bad))
PYEOF
done
echo "PASS aminet $V: packages in $O (not uploaded)"
