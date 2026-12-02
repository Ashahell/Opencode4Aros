# Toolchain container: the frozen AROS ABI v1 SDK (ci/sdk-freeze.sh) and the cross-built
# deps (ci/build-deps.sh) plus the host test tools. The repository is mounted, not copied.
#   ci/container.sh build          build the image (context: build/sdk + build/deps/aros)
#   ci/container.sh make test aros run make targets inside it
# The SDK host binaries need glibc >= 2.44, hence Arch.
FROM archlinux:latest
RUN pacman -Syu --noconfirm --needed base-devel clang jansson openssl python git libarchive \
 && pacman -Scc --noconfirm
COPY sdk /opt/oc-aros/sdk
COPY deps /opt/oc-aros/deps
# collect-aros looks for ld.lld and the SDK libs at the paths it was built with
ARG TCBIN
ARG DEVLIB
RUN set -e; if [ -n "$TCBIN" ]; then mkdir -p "$(dirname "$TCBIN")"; ln -s /opt/oc-aros/sdk/toolchain/bin "$TCBIN"; fi; \
    if [ -n "$DEVLIB" ]; then mkdir -p "$(dirname "$DEVLIB")"; ln -s /opt/oc-aros/sdk/Developer/lib "$DEVLIB"; fi
ENV AROS_SDKROOT=/opt/oc-aros/sdk AROS_DEPS=/opt/oc-aros/deps
WORKDIR /src
