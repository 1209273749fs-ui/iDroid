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
# Where the daemon was not there to do it.
G=/data/adb/idroid-gestures.state; LEFT=0
if [ -s $G ]; then
  while read -r g is; do
    [ "$(settings get system "$g" 2>/dev/null </dev/null)" = none ] && settings put system "$g" "$is" >/dev/null 2>&1 </dev/null
    case "$(settings get system "$g" 2>/dev/null </dev/null)" in ''|none|*[!a-z_0-9]*) LEFT=1 ;; esac
  done < $G
fi
[ $LEFT = 0 ] && rm -f $G  # else it still says what stood there
R=/data/adb/idroid-ramp.state; [ -s $R ] && { cat $R > /proc/sys/kernel/sched_pelt_multiplier 2>/dev/null; rm -f $R; }
rm -rf /data/adb/idroid-xring-boost /data/local/tmp/idroid-boost.state /data/adb/idroid-hold.list /data/local/tmp/idroid-hold.log
