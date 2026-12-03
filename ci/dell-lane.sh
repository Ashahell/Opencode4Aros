#!/bin/sh
# Dell twin lane: the Dell E6320's own USB stick (a copy, build/dellvm/stick.img) under QEMU,
# 4 CPUs, e1000, kernel debug on serial. Runs INSIDE a private network namespace
# (unshare -r -n), so the guest's 192.168.1.81 is this namespace's loopback:
#   - opencode serve   127.0.0.1:4196  (guest: 192.168.1.81:4196), isolated XDG dirs
#   - spike server     127.0.0.1:9292 / bulk 9192 (the stick's agent dials 192.168.1.81:9292 as e6320)
# Monitor: unix socket build/dellvm/monitor.sock. Spool: build/dellvm/spool.
# Usage: unshare -r -n --kill-child ci/dell-lane.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VM=$ROOT/build/dellvm
SPIKE=$ROOT/build/vm/spike/spike_server.py
ip link set lo up
mkdir -p "$VM/spool/jobs" "$VM/spool/results" "$VM/spool/done" "$VM/xdg"
echo '[{"name":"e6320","spool":"'"$VM/spool"'"}]' >"$VM/spool/pairs.json"
PW=$(cat "$ROOT/build/vm/password")

XDG_CONFIG_HOME=$VM/xdg/config XDG_DATA_HOME=$VM/xdg/data XDG_STATE_HOME=$VM/xdg/state XDG_CACHE_HOME=$VM/xdg/cache \
OPENCODE_FLAGS=machines OPENCODE_PASSWORD=$PW \
  opencode serve --hostname 127.0.0.1 --port 4196 >"$VM/opencode.log" 2>&1 &

python3 -u "$SPIKE" serve --port 9292 --bulk-port 9192 --spool "$VM/spool" --pairs "$VM/spool/pairs.json" \
  >"$VM/spike.log" 2>&1 &

qemu-system-x86_64 -name dell_twin -m 4096 -smp 4 -enable-kvm -cpu host \
  -drive if=none,id=stick,file="$VM/stick.img",format=raw,cache=writeback \
  -device usb-ehci,id=ehci -device usb-storage,bus=ehci.0,drive=stick,bootindex=0 \
  -usb -device usb-tablet -vga virtio -display "${VM_DISPLAY:-none}" \
  -monitor unix:"$VM/monitor.sock",server,nowait -serial file:"$VM/serial.log" \
  -netdev user,id=n0,net=192.168.1.0/24,host=192.168.1.81,ipv6=off -device e1000,netdev=n0 \
  >"$VM/qemu.log" 2>&1 &
echo "dell twin up (see $VM/*.log)"
wait
