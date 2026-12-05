#!/bin/sh
# OpenCode-for-AROS test lane. Runs INSIDE a private network namespace
# (unshare -r -n), so the guest's 10.0.2.2 is this namespace's loopback and no
# other lane's ports are touched:
#   - opencode serve      127.0.0.1:4096  (guest: 10.0.2.2:4096), isolated XDG dirs
#   - spike server        127.0.0.1:9295/9195 (the cloned guest's agent dials 9295)
#   - QEMU                build/vm/oc_dh0.img (clone of the riqemu1 ABIv1 disk)
#     net0 rtl8139 10.0.2.15 carries the agent; net1 e1000 10.0.3.15 (host 10.0.3.2) is the
#     test path the plan asks for (the image notes e1000 once wedged on bursts, so the
#     agent stays on rtl8139)
# Monitor: unix socket build/vm/monitor.sock. Spool: build/vm/spool (file-based,
# so `spike_server.py submit --spool build/vm/spool` works from outside the netns).
# Usage: unshare -r -n --kill-child ci/vm-lane.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VM=$ROOT/build/vm
SPIKE=$ROOT/build/vm/spike/spike_server.py
ip link set lo up
mkdir -p "$VM/spool/jobs" "$VM/spool/results" "$VM/spool/done" "$VM/xdg"
echo '[{"name":"anon","spool":"'"$VM/spool"'"}]' >"$VM/spool/pairs.json"
[ -f "$VM/password" ] || head -c 18 /dev/urandom | base64 | tr -d '/+=' >"$VM/password"

XDG_CONFIG_HOME=$VM/xdg/config XDG_DATA_HOME=$VM/xdg/data XDG_STATE_HOME=$VM/xdg/state XDG_CACHE_HOME=$VM/xdg/cache \
OPENCODE_FLAGS=machines OPENCODE_PASSWORD=$(cat "$VM/password") \
  opencode serve --hostname 0.0.0.0 --port 4096 >"$VM/opencode.log" 2>&1 &

python3 -u "$SPIKE" serve --port 9295 --bulk-port 9195 --spool "$VM/spool" --pairs "$VM/spool/pairs.json" \
  >"$VM/spike.log" 2>&1 &

qemu-system-x86_64 -name oc_aros -m 2048 -smp 2 -enable-kvm -cpu host \
  -drive file="$VM/oc_dh0.img",format=raw,if=ide,index=0,media=disk,cache=writeback \
  -boot c -vga vmware -display "${VM_DISPLAY:-none}" \
  -monitor unix:"$VM/monitor.sock",server,nowait \
  -serial file:"$VM/serial.log" -netdev user,id=net0,ipv6=off -device rtl8139,netdev=net0 \
  -netdev user,id=net1,net=10.0.3.0/24,ipv6=off -device e1000,netdev=net1 \
  -usb -device usb-tablet >"$VM/qemu.log" 2>&1 &
echo "lane up: opencode=$! (see $VM/*.log)"

# Reconnect storm (Phase 7): writing a number of seconds to build/vm/storm.go starts
# tests/live/storm.sh here, a chaos proxy on :4097 (guest: 10.0.2.2:4097 or 10.0.3.2:4097) in
# front of the server, and drive.py; its report goes to build/vm/storm.log.
# Soak (Phase 7): writing a number of seconds to build/vm/soak.go starts tests/live/drive.py on
# the server for that long, in the background; its summary goes to build/vm/soak-drive.log.
(while :; do
  if [ -f "$VM/soak.go" ]; then
    secs=$(cat "$VM/soak.go"); rm -f "$VM/soak.go"
    python3 -I "$ROOT/tests/live/drive.py" http://127.0.0.1:4096 "$(cat "$VM/password")" "$secs" \
      >"$VM/soak-drive.log" 2>&1 &
  fi
  if [ -f "$VM/storm.go" ]; then
    secs=$(cat "$VM/storm.go"); rm -f "$VM/storm.go"
    LISTEN=0.0.0.0:4097 BASE=http://127.0.0.1:4096 PW=$(cat "$VM/password") \
      "$ROOT/tests/live/storm.sh" - "$secs" >"$VM/storm.log" 2>&1 || true
  fi
  sleep 1
done) &
wait
