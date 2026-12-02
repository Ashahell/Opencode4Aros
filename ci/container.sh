#!/bin/sh
# Toolchain container (ci/Dockerfile).
#   ci/container.sh build            build the image oc-aros-toolchain:<sdk freeze date>
#   ci/container.sh make TARGET...   run make in it with the repository mounted at /src
set -eu
cd "$(dirname "$0")/.."
TAG=$(sed -n 's/^frozen=\([0-9-]*\)T.*/\1/p' build/sdk/SOURCE 2>/dev/null || echo latest)
IMG=oc-aros-toolchain:${TAG:-latest}
case "${1:-}" in
  build)
    ctx=build/container-ctx            # same filesystem as build/sdk: reflink/hardlink copies are cheap
    rm -rf "$ctx"; mkdir -p "$ctx"
    trap 'rm -rf "$ctx"' EXIT
    cp ci/Dockerfile "$ctx/"
    cp -a --reflink=auto build/sdk "$ctx/sdk"
    cp -a --reflink=auto build/deps/aros "$ctx/deps"
    if find "$ctx" -type l -lname '/*' | grep -q .; then echo "absolute symlinks in the SDK; rerun ci/sdk-freeze.sh" >&2; exit 1; fi
    # collect-aros has the toolchain's bin dir and the SDK lib dir of the machine that built it
    # compiled in; map both onto the frozen copies inside the image.
    tcbin=$(strings build/sdk/tools/collect-aros | sed -n 's|^\(/.*\)/bin//*ld\.lld$|\1/bin|p' | head -1)
    devlib=$(strings build/sdk/tools/collect-aros | grep -m1 '^/.*/AROS/Developer/lib$' || true)
    docker build --build-arg TCBIN="$tcbin" --build-arg DEVLIB="$devlib" -t "$IMG" -t oc-aros-toolchain:latest "$ctx" ;;
  make)
    shift
    exec docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -e HOME=/tmp "$IMG" make "$@" ;;
  *) echo "usage: ci/container.sh build | make TARGET..." >&2; exit 2 ;;
esac
