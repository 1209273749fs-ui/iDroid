#!/system/bin/sh
# KernelSU Manager Action button: inspect live XRING O3 status, thermal profile & ensure daemon is running
MODDIR=${0%/*}
LIVE_DIR="/data/adb/idroid-xring-boost"
PIDFILE="/data/local/tmp/idroid-boostd.pid"
LOGFILE="/data/local/tmp/idroid-boost.log"
THERMALLOG="/data/local/tmp/idroid-thermal.log"
STATEFILE="/data/local/tmp/idroid-boost.state"

echo "=== iDroid 玄戒 O3 独享模式 v1.36 状态面板 ==="

RUNNING=0
if [ -f "$PIDFILE" ]; then
  PID=$(cat "$PIDFILE" 2>/dev/null)
  if [ -n "$PID" ] && [ -d "/proc/$PID" ]; then
    RUNNING=1
    echo "守护进程: 运行中 (PID $PID)"
  fi
fi

if [ "$RUNNING" -eq 0 ]; then
  mkdir -p "$LIVE_DIR"
  if [ -f "$MODDIR/bin/idroid-boostd.sh" ]; then
    cp -f "$MODDIR/bin/idroid-boostd.sh" "$LIVE_DIR/idroid-boostd.sh"
    chmod 0755 "$LIVE_DIR/idroid-boostd.sh"
  fi
  if [ -f "$LIVE_DIR/idroid-boostd.sh" ]; then
    if command -v setsid >/dev/null 2>&1; then
      setsid /system/bin/sh "$LIVE_DIR/idroid-boostd.sh" </dev/null >/dev/null 2>&1 &
    else
      nohup /system/bin/sh "$LIVE_DIR/idroid-boostd.sh" </dev/null >/dev/null 2>&1 &
    fi
    sleep 1
    echo "守护进程: 已重新启动 (PID $(cat "$PIDFILE" 2>/dev/null))"
  else
    echo "守护进程: 未找到脚本"
  fi
fi

if [ -f "$STATEFILE" ]; then
  echo "独享状态: $(cat "$STATEFILE" 2>/dev/null)"
else
  echo "独享状态: 待机中（打开 iDroid 时自动激活）"
fi

echo ""
echo "--- 内存与 ZRAM ---"
if [ -s /dev/idroid-memory-low.blocked ] && [ "$(cat /dev/idroid-memory-low.blocked)" = "$(cat "$PIDFILE" 2>/dev/null)" ]; then
  echo "动态内存保护已暂停（外部更改或写入失败），直到模块服务重新启动"
fi
awk '/^MemTotal:|^MemAvailable:|^Cached:/ {printf "%-14s %6.2f GB\n", $1, $2/1048576}' /proc/meminfo 2>/dev/null
awk 'NR>1 {printf "ZRAM 已用:     %6.2f GB / %.2f GB\n", $4/1048576, $3/1048576}' /proc/swaps 2>/dev/null
echo "swappiness:    $(cat /proc/sys/vm/swappiness 2>/dev/null)"

echo ""
echo "--- 玄戒 O3 频率与温度 ---"
for p in 0 4 8; do
  f=$(cat /sys/devices/system/cpu/cpufreq/policy$p/scaling_cur_freq 2>/dev/null)
  [ -n "$f" ] && echo "CPU policy$p:   $((f / 1000)) MHz"
done
for z in /sys/class/thermal/thermal_zone*; do
  t=$(cat "$z/type" 2>/dev/null)
  case "$t" in
    cpu-8-1|cpu-8-2|gpu-ss-1|gpu-ss-2)
      v=$(cat "$z/temp" 2>/dev/null)
      [ -n "$v" ] && echo "温度 $t: $((v / 1000))°C"
      ;;
  esac
done

echo ""
echo "--- 前台功耗与发热元凶采样 (最近 10 条) ---"
if [ -f "$THERMALLOG" ]; then
  tail -n 10 "$THERMALLOG"
else
  echo "(暂无前台采样，打开 iDroid 停留 20 秒以上即可自动记录)"
fi

echo ""
echo "--- 最近日志 ---"
if [ -f "$LOGFILE" ]; then
  tail -n 8 "$LOGFILE"
else
  echo "(暂无日志)"
fi
