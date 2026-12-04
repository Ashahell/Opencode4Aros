#!/bin/sh
# Install and start the daily upstream timer for this checkout (systemd user units).
#   ci/systemd/install.sh            install and enable
#   ci/systemd/install.sh remove     disable and remove
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
U=$HOME/.config/systemd/user
if [ "${1:-}" = remove ]; then
  systemctl --user disable --now opencode-aros-upstream.timer || true
  rm -f "$U/opencode-aros-upstream.service" "$U/opencode-aros-upstream.timer"
  systemctl --user daemon-reload
  exit 0
fi
mkdir -p "$U"
sed "s|@ROOT@|$ROOT|g" "$ROOT/ci/systemd/opencode-aros-upstream.service" >"$U/opencode-aros-upstream.service"
cp "$ROOT/ci/systemd/opencode-aros-upstream.timer" "$U/opencode-aros-upstream.timer"
systemctl --user daemon-reload
systemctl --user enable --now opencode-aros-upstream.timer
systemctl --user list-timers opencode-aros-upstream.timer --no-pager
