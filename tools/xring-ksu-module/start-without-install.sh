#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Starts the boost daemon beside this file with no module installed: KernelSU installs none while
# a metamodule is disabled or awaits a reboot, and a reboot would end a temporary root. As root:
#   sh start-without-install.sh         starts it, in place of the one that runs
#   sh start-without-install.sh stop    stops it, which restores Android's settings
# It lasts until the phone restarts. Changes no module.
HERE=$(cd "$(dirname "$0")" && pwd)
LIVE_DIR=/data/adb/idroid-xring-boost
PIDFILE=/data/local/tmp/idroid-boostd.pid
[ "$(id -u)" = 0 ] || { echo "需要 root 权限运行"; exit 1; }
if [ "$1" != stop ] && [ ! -f "$HERE/bin/idroid-boostd.sh" ]; then
  echo "找不到 $HERE/bin/idroid-boostd.sh，请把整个压缩包解压后再运行"
  exit 1
fi

# The old one restores the settings as it ends, once its present step is over.
OLD_PID=$(cat "$PIDFILE" 2>/dev/null)
if [ -n "$OLD_PID" ] && tr '\0' ' ' < "/proc/$OLD_PID/cmdline" 2>/dev/null | grep -q 'idroid-boostd'; then
  kill "$OLD_PID"
  n=0
  while [ -d "/proc/$OLD_PID" ]; do
    [ "$n" -ge 30 ] && { echo "旧进程 $OLD_PID 没有退出，这次没有启动新的"; exit 1; }
    sleep 1
    n=$((n + 1))
  done
  echo "旧进程已退出"
fi
rm -f "$PIDFILE"
[ "$1" = stop ] && { echo "已停止"; exit 0; }

mkdir -p "$LIVE_DIR"
cp -f "$HERE/bin/idroid-boostd.sh" "$LIVE_DIR/idroid-boostd.sh" || exit 1
chmod 0755 "$LIVE_DIR/idroid-boostd.sh"
if command -v setsid >/dev/null 2>&1; then
  setsid /system/bin/sh "$LIVE_DIR/idroid-boostd.sh" </dev/null >/dev/null 2>&1 &
else
  nohup /system/bin/sh "$LIVE_DIR/idroid-boostd.sh" </dev/null >/dev/null 2>&1 &
fi
sleep 2
NEW_PID=$(cat "$PIDFILE" 2>/dev/null)
if [ -n "$NEW_PID" ] && [ -d "/proc/$NEW_PID" ]; then
  echo "已启动 v1.18（PID $NEW_PID）"
else
  echo "没有启动成功"
  exit 1
fi
