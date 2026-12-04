#!/bin/sh
# Cross-build the GNU tools the machine worker offers on AROS: coreutils, grep, sed, diffutils,
# patch, findutils (GNU sources with AROS-contrib's diffs) and abc-shell (sh, from AROS-contrib),
# with the native toolchain's cross gcc (ci/nativegcc-cross.sh) against one SDK.
#   ci/gnutools-build.sh [SDK] [PKG...]      SDK: build/sdk (default) or build/sdk-dell
# Sources: build/gnutools/dl (GNU tarballs, signatures checked) and build/gnutools/contrib/gnu
# (sparse clone of aros-development-team/contrib). Result: build/gnutools/out-<sdk>/bin, logs beside.
# AROS localtime() leaves tm_zone NULL, which gnulib's strftime reads (diff -u crashed): configure is
# told struct tm has no tm_zone, so gnulib uses tzname. getrandom comes from the shim (see there).
# gnulib replaces fflush and fclose when it cannot test fflush on input streams (cross build);
# its fclose then failed on AROS ("sort: close failed: Bad file number"): the C library's is used.
set -eu
cd "$(dirname "$0")/.."
ROOT=$PWD
G=$ROOT/build/gnutools
N=$ROOT/build/nativegcc
SDK=${1:-build/sdk}; [ $# -gt 0 ] && shift
TAG=$(basename "$SDK")
SYSROOT=$ROOT/$SDK/Developer
OUT=$G/out-$TAG
W=$G/work-$TAG
J=$(nproc)
PKGS=${*:-coreutils grep sed diffutils patch findutils sh}
export PATH=$N/cross/bin:$PATH
mkdir -p "$OUT/bin" "$W"
# the shim: an 8 MB stack, a getrusage that does not fault, and pthread without the SDK's
# libpthread (whose init faults before main on these machines); see ci/nativegcc-pthread.c
SHIM=$N/shim/$TAG
[ -f "$SHIM/libocpthread.a" ] || { echo "build the shim first (ci/nativegcc-native.sh)"; exit 1; }
TF="-O2 -mcmodel=large -mno-red-zone -std=gnu99 -Wno-implicit-function-declaration -Wno-implicit-int -Wno-incompatible-pointer-types -Wno-int-conversion"
CC="x86_64-aros-gcc --sysroot=$SYSROOT"
# printf size letters AROS lacks (t, j, hh): ci/gnutools-shim.c, reached with --wrap
$CC $TF -c "$ROOT/ci/gnutools-shim.c" -o "$W/gnutools-shim.o"
rm -f "$W/libgnushim.a" && x86_64-aros-ar rcs "$W/libgnushim.a" "$W/gnutools-shim.o"
WRAP=""
for f in printf fprintf sprintf snprintf vprintf vfprintf vsprintf vsnprintf asprintf vasprintf dprintf vdprintf \
         __posixc_printf __posixc_fprintf __posixc_vprintf __posixc_vfprintf; do
  WRAP="$WRAP -Wl,--wrap=$f"
done
# -nix: POSIX paths (/RAM/x, ., ..), as sh passes them; NIX= builds tools for AmigaShell paths
NIX=${NIX--nix}
LDF="-L$SHIM -L$W -Wl,-u,pthread_once -locpthread -Wl,-u,__wrap_vfprintf -lgnushim$WRAP"

gnu() {   # gnu NAME VERSION DIFF [configure options...]
  name=$1 ver=$2 diff=$3; shift 3
  src=$W/$name-$ver
  rm -rf "$src" && tar -C "$W" -xf "$G/dl/$name-$ver.tar.xz"
  (cd "$src" && patch -s -p1 -F3 <"$G/contrib/gnu/$name/$diff") >"$W/$name.log" 2>&1
  # our own fixes on top (ci/patches/<name>-<version>-oc-*.diff)
  for d in "$ROOT"/ci/patches/"$name-$ver"-oc-*.diff; do
    [ -f "$d" ] && (cd "$src" && patch -s -p1 <"$d") >>"$W/$name.log" 2>&1
  done
  mkdir -p "$src/_b" && cd "$src/_b"
  CC="$CC" CFLAGS="$TF" LDFLAGS="$LDF $NIX" AR=x86_64-aros-ar RANLIB=x86_64-aros-ranlib \
    ../configure --build=x86_64-pc-linux-gnu --host=x86_64-aros --prefix=/Developer \
    --disable-nls --disable-year2038 ac_cv_member_struct_tm_tm_zone=no ac_cv_func_getrandom=yes \
    gl_cv_func_fflush_stdin=yes gl_cv_func_fclose_stdin=yes "$@" >>"$W/$name.log" 2>&1
  # the AROS diffs patch configure and the files it is made from: do not run autotools again
  AT="ACLOCAL=true AUTOCONF=true AUTOMAKE=true AUTOHEADER=true MAKEINFO=true"
  make -j"$J" $AT >>"$W/$name.log" 2>&1 || { tail -20 "$W/$name.log"; exit 1; }
  make install $AT DESTDIR="$W/inst" >>"$W/$name.log" 2>&1 || { tail -20 "$W/$name.log"; exit 1; }
  cd "$ROOT"
  echo "built $name $ver"
}

for p in $PKGS; do case $p in
  # AROS nl_langinfo knows no month or day names (ls printed none): gnulib's own one is used
  coreutils) gnu coreutils 9.11 coreutils-9.11-aros.diff --enable-no-install-program=stdbuf \
               GETHOSTNAME_LIB=-lnet LIBS=-lnet ac_cv_func_nl_langinfo=no ac_cv_header_langinfo_h=no ;;
  grep)      gnu grep 3.12 grep-3.12-aros.diff ;;
  sed)       gnu sed 4.10 sed-4.10-aros.diff ;;
  diffutils) gnu diffutils 3.12 diffutils-3.12-aros.diff gl_cv_func_strcasecmp_works=yes ;;
  # patch asks questions on /dev/tty when stdout is a console; on AROS that path is volume
  # "dev:" and opens an "insert volume" requester that stops the shell: no tty, take defaults
  patch)     gnu patch 2.8 patch-2.8-aros.diff 'CPPFLAGS=-DTTY_DEVICE=\"\"' ;;
  # xargs and find -exec run commands with SystemTags, not vfork (ci/patches/findutils-*-oc-spawn.diff)
  findutils) gnu findutils 4.11.0 findutils-4.11.0-aros.diff ;;
  # abc-shell runs each command in a new process; after a few dozen commands in all (one sh or
  # many) a command faulted on SMP AROS ("Stack extends out of range" in KrnSwitch, C:List too)
  # until the machine rebooted. Running commands in sh's own process instead ran the system-wide
  # descriptor table (fd.library) out ("too many files open in shell") until a reboot. So sh is
  # offered as a tool, not as the worker's shell (AmigaShell, GNU tools first on the path).
  sh)        S=$G/contrib/gnu/abc-shell; mkdir -p "$W/sh"
             for f in amigaos alloc c_ksh c_sh c_test environ eval exec expr history io jobs \
                      lex main misc missing path shf sigact syn table trap tree tty var version; do
               $CC $TF -w -DAMIGA -DPOSIXLY_CORRECT -DHISTORY -DAUTOINIT -D__USE_RUNCOMMAND__ \
                 -DUSE_TEMPFILES -I"$S" -c "$S/$f.c" -o "$W/sh/$f.o"
             done
             mkdir -p "$W/inst/Developer/bin"
             $CC -nix -o "$W/inst/Developer/bin/sh" "$W"/sh/*.o $LDF -lm
             echo "built sh (abc-shell)" ;;
  *) echo "unknown package $p"; exit 1 ;;
esac; done
cp "$W"/inst/Developer/bin/* "$OUT/bin/"
for f in "$OUT"/bin/*; do
  if file "$f" | grep -q ELF; then x86_64-aros-strip --strip-debug "$f"; fi
done
rm -rf "$G/stage-$TAG" && mkdir -p "$G/stage-$TAG/Developer/bin" && cp "$OUT"/bin/* "$G/stage-$TAG/Developer/bin/"
(cd "$G/stage-$TAG" && tar --format=ustar -cf "../gnu-$TAG.tar" Developer)   # ocfetch -x ... SYS:
echo "PASS gnutools $TAG: $(ls "$OUT/bin" | wc -l) programs in $OUT/bin"
