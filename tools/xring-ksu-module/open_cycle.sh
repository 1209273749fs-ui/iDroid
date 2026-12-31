#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 在一组开关应用测试前后运行，记下 iDroid 日志的起点并取出这一组的结果：
#   sh open_cycle.sh begin 目录 组名      开始前
#   sh open_cycle.sh end   目录 组名      做完后
F=/data/data/dev.idroid.panel/files/duo/ikernel.log
W=$1; D=$2; G=$3
[ -n "$G" ] && [ -d "$D" ] && [ -f "$F" ] || { echo '用法: sh open_cycle.sh begin|end 目录 组名'; exit 1; }
# 内存回收的设置和累计计数
memory() { echo "lru_gen=$(cat /sys/kernel/mm/lru_gen/enabled 2>/dev/null) swappiness=$(cat /proc/sys/vm/swappiness)"; cat /proc/vmstat /proc/pressure/memory; grep -E '^(MemFree|MemAvailable|Cached|SwapFree|Mlocked):' /proc/meminfo; k=$(pgrep -x kswapd0 | head -n 1); set -- $(cat "/proc/$k/stat"); echo "kswapd_ticks $((${14} + ${15}))"; }
case "$W" in
  begin) wc -l < "$F" | tr -d ' ' > "$D/$G.from"; cut -d. -f1 /proc/uptime > "$D/$G.time"
         cp /data/data/dev.idroid.panel/files/duo/ikernel.args "$D/$G.args" 2>/dev/null || : > "$D/$G.args"
         cp /data/data/dev.idroid.panel/files/duo/gpu-host.args "$D/$G.gpuargs" 2>/dev/null || : > "$D/$G.gpuargs"
         [ -e /data/adb/idroid-no-gpu-floor ] && echo off > "$D/$G.floor" || echo on > "$D/$G.floor"
         memory > "$D/$G.mem0"; echo "已开始 $G" ;;
  end) [ -f "$D/$G.from" ] || { echo "没有先运行 begin"; exit 1; }
       memory > "$D/$G.mem1"
       cut -d. -f1 /proc/uptime >> "$D/$G.time"
       tail -n "+$(($(cat "$D/$G.from") + 1))" "$F" > "$D/$G.log"
       cp /data/data/dev.idroid.panel/files/duo/gpu-host.log "$D/$G.gpu.log"
       cp /data/local/tmp/idroid-hold.log "$D/$G.hold.log" 2>/dev/null || : > "$D/$G.hold.log"
       for p in $(pidof libgpuhost.so); do grep "Max realtime" "/proc/$p/limits"; done > "$D/$G.limits"
       grep -aE "swap rhythm|swap holds|late frames" "$D/$G.log" | tail -n 6; echo "已结束 $G" ;;
  *) echo "第一个词只能是 begin 或 end"; exit 1 ;;
esac
