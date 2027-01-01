#!/bin/sh
# build.sh TARGET - build and lint the test program. TARGET: aros-x86_64 or aros-x86_64-dell, with
# AROS_SDKROOT set to that target's SDK. Output: build/s18/TARGET/aroscalls. Needs ~/Work/blood-aros.
set -e
T=${1:?usage: build.sh aros-x86_64|aros-x86_64-dell}; : "${AROS_SDKROOT:?set AROS_SDKROOT}"
cd "$(dirname "$0")"; O=$PWD/../../build/s18/$T; mkdir -p "$O"
BLOOD_JOBS=2 "$HOME/Work/blood-aros/aros/bin/aros-blood" build -o "$O/aroscalls"
python3 -I "$HOME/.agents/skills/aros-architecture/aros_lint.py" "$O/aroscalls" | tail -n 1
python3 -I "$HOME/Work/blood-aros/aros/tests/reloc32.py" "$O/aroscalls"
