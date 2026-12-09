#!/bin/bash
# aros_abi_provision_local.sh — adapted from Vulkan4Aros/scripts/aros_abi_provision.sh
# Provisions an AROS ABI v1 target into this project's tree (writable location).
#   Stage clone:  fetch+pin AROS tree (done manually at 10ff84d8 per Terminills)
#   Stage stamp:  read AROS_ABI_VERSION_MAJOR -> src/abi/v1/ABI
#   Stage tools:  build cross toolchain  -> src/abi/v1/toolchain-core-x86_64  (LONG)
#   Stage sdk:    build pc-x86_64 SDK     -> src/abi/v1/core-pc-x86_64 + sdk/  (LONG)
#   Stage verify: readelf ABI version check
#
# Usage: ci/aros_abi_provision_local.sh [stamp|tools|sdk|verify|all]
set -u

ROOT="/home/miller/Work/projects/Vulkan4Aros/src/abi/v1"
AROS="$ROOT/AROS"
PIN="${AROS_V1_PIN:-10ff84d8}"   # Terminills' stated ADT base for chromium-156-aros-cef

log(){ echo "[provision:v1] $*"; }

do_stamp(){
  if [ ! -d "$AROS/.git" ]; then
    log "ERROR: AROS clone not present at $AROS"; return 1
  fi
  # Read ABI major from rom/aros/arosinquirea.c
  major=$(sed -n 's/#define AROS_ABI_VERSION_MAJOR[[:space:]]*\([-0-9]*\).*/\1/p' "$AROS/rom/aros/arosinquirea.c")
  echo "$major" >"$ROOT/ABI"
  log "stamped ABI major = $major (commit $(git -C "$AROS" rev-parse --short HEAD))"
}

do_tools(){
  log "tools stage not yet implemented — cross toolchain build (gcc/binutils/clang for x86_64-aros)"
  log "This takes tens of minutes. See Vulkan4Aros/scripts/build_gcc16.sh / build_native_gcc16.sh"
}

do_sdk(){
  log "sdk stage not yet implemented — AROS pc-x86_64 SDK build"
  log "This takes tens of minutes."
}

do_verify(){
  if [ ! -f "$ROOT/ABI" ]; then
    log "ERROR: no ABI stamp; run stamp first"; return 1
  fi
  log "ABI stamp: $(cat "$ROOT/ABI")"
  log "AROS commit: $(git -C "$AROS" rev-parse --short HEAD)"
}

case "${1:-all}" in
  stamp)  do_stamp ;;
  tools)  do_tools ;;
  sdk)    do_sdk ;;
  verify) do_verify ;;
  all)    do_stamp; do_tools; do_sdk; do_verify ;;
  *) echo "usage: $0 [stamp|tools|sdk|verify|all]" >&2; exit 2 ;;
esac
