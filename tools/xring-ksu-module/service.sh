#!/system/bin/sh
# Start iDroid XRING O3 boost daemon at boot (for permanent KernelSU/Magisk setups)
MODDIR=${0%/*}

while [ "$(getprop sys.boot_completed)" != "1" ]; do
  sleep 2
done
sleep 5

LIVE_DIR="/data/adb/idroid-xring-boost"
mkdir -p "$LIVE_DIR"
cp -f "$MODDIR/bin/idroid-boostd.sh" "$LIVE_DIR/idroid-boostd.sh"
chmod 0755 "$LIVE_DIR/idroid-boostd.sh"

PIDFILE="/data/local/tmp/idroid-boostd.pid"
if [ -f "$PIDFILE" ]; then
  OLD_PID=$(cat "$PIDFILE" 2>/dev/null)
  if [ -n "$OLD_PID" ] && [ -d "/proc/$OLD_PID" ]; then
    exit 0
  fi
fi

nohup /system/bin/sh "$LIVE_DIR/idroid-boostd.sh" >/dev/null 2>&1 </dev/null &
