#!/system/bin/sh
# KernelSU uninstall hook: stop daemon and restore all kernel settings cleanly
PIDFILE="/data/local/tmp/idroid-boostd.pid"
if [ -f "$PIDFILE" ]; then
  PID=$(cat "$PIDFILE" 2>/dev/null)
  if [ -n "$PID" ] && [ -d "/proc/$PID" ]; then
    kill -TERM "$PID" 2>/dev/null
    sleep 1
  fi
  rm -f "$PIDFILE"
fi
rm -rf /data/adb/idroid-xring-boost /data/local/tmp/idroid-boost.state /data/adb/idroid-hold.list /data/local/tmp/idroid-hold.log
