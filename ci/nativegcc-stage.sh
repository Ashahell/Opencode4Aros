#!/bin/sh
# Stage the native AROS toolchain for one SDK into build/nativegcc/stage-<sdk>/Developer and
# pack it as build/nativegcc/stage-<sdk>.tar. Layout, as AROS sees it once Developer: is assigned:
#   bin/{gcc,cpp,as,ld,ar,nm,objdump,...}  libexec/gcc/x86_64-aros/16.2.0/{cc1,collect2,collect-aros}
#   lib/gcc/x86_64-aros/16.2.0/{libgcc.a,include}  include/ lib/  (the SDK's C headers and link libraries)
# The SDK's C++/LLVM/Vulkan/boost parts are left out: this toolchain is C only.
#   [TOOLS_ONLY=1] ci/nativegcc-stage.sh [SDK]      SDK: build/sdk (default) or build/sdk-dell
# TOOLS_ONLY=1 leaves out the SDK headers and libraries, for a machine whose AROS:Developer has them.
set -eu
cd "$(dirname "$0")/.."
N=build/nativegcc
SDK=${1:-build/sdk}
TAG=$(basename "$SDK")
NAT=$N/native-$TAG/Developer
ST=$N/stage-$TAG
D=$ST/Developer
rm -rf "$ST" && mkdir -p "$D/bin" "$D/libexec" "$D/lib/gcc/x86_64-aros/16.2.0" "$D/include" "$D/lib"
for t in gcc cpp as ld ar nm objdump objcopy ranlib readelf size strings strip; do
  cp -L "$NAT/bin/$t" "$D/bin/$t"
done
cp -a "$NAT/libexec/gcc" "$D/libexec/"
# gcc looks for as in its program folders, not bin/; the tool folder it builds from
# "../../../../x86_64-aros/bin" has ".." parts AROS cannot follow, so as goes beside cc1
cp -L "$NAT/bin/as" "$D/libexec/gcc/x86_64-aros/16.2.0/as"
L=$D/libexec/gcc/x86_64-aros/16.2.0
rm -f "$L/install-tools" -r "$L/install-tools" "$L/lto-wrapper"
cp "$L/collect2" "$L/collect-aros"            # gcc's LINKER_NAME on AROS is collect-aros
G=$N/cross/lib/gcc/x86_64-aros/16.2.0
cp "$G/libgcc.a" "$G/libgcov.a" "$D/lib/gcc/x86_64-aros/16.2.0/"
cp -a "$G/include" "$D/lib/gcc/x86_64-aros/16.2.0/"
rm -rf "$D/lib/gcc/x86_64-aros/16.2.0/include/c++"     # C only
# fixincludes copied fixed SDK headers here; keep only gcc's own limits headers so the
# machine's own headers are used
mkdir -p "$D/lib/gcc/x86_64-aros/16.2.0/include-fixed"
cp "$G/include-fixed/README" "$D/lib/gcc/x86_64-aros/16.2.0/include-fixed/"
if [ -z "${TOOLS_ONLY:-}" ]; then
(cd "$SDK/Developer/include" && tar cf - --exclude=boost --exclude=llvm --exclude=llvm-c \
   --exclude=clang --exclude=clang-c --exclude=lld --exclude=vulkan --exclude=c++ --exclude='*.info' .) \
  | (cd "$D/include" && tar xf -)
for f in "$SDK"/Developer/lib/*.a "$SDK"/Developer/lib/*.o; do
  case $(basename "$f") in libLLVM*|libclang*|liblld*|libc++*|libunwind*|libMLIR*|libPolly*) continue ;; esac
  cp "$f" "$D/lib/"
done
fi
for f in "$D"/bin/* "$L"/as "$L"/cc1 "$L"/collect2 "$L"/collect-aros; do "$N/cross/bin/x86_64-aros-strip" --strip-debug "$f"; done
(cd "$ST" && tar cf "../stage-$TAG.tar" Developer)
du -sh "$D" "$N/stage-$TAG.tar"
echo "PASS nativegcc-stage $TAG: $(find "$D" -type f | wc -l) files"
