#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# iDroid 被系统杀掉之后马上运行：sh oom_evidence.sh 目录 名字。只读，不改任何设置。
[ -d "$1" ] && [ -n "$2" ] || { echo '用法: sh oom_evidence.sh 目录 名字'; exit 1; }
O=$1/oom-$2; mkdir -p "$O"; F=/data/data/dev.idroid.panel/files/duo
dmesg > "$O/dmesg.all" 2>/dev/null
# 内核杀进程的记录前后各带几十行，里面有当时的内存账
grep -n -i -B 5 -A 90 -E 'invoked oom-killer|Out of memory|oom_reaper|oom-kill:' "$O/dmesg.all" | tail -n 600 > "$O/dmesg.oom"
tail -n 300 "$O/dmesg.all" > "$O/dmesg.tail"; rm -f "$O/dmesg.all"
logcat -b events,system,main -d -t 20000 2>/dev/null | grep -E 'am_kill|am_proc_died|lowmemorykiller|lmkd|killinfo' | tail -n 200 > "$O/kills.txt"
dumpsys activity exit-info dev.idroid.panel | head -n 120 > "$O/exit.txt"
{ date; cat /proc/uptime /proc/meminfo /proc/vmstat /proc/pressure/memory /proc/swaps
  for f in /sys/kernel/mm/lru_gen/enabled /sys/kernel/mm/lru_gen/min_ttl_ms /proc/sys/vm/swappiness /proc/sys/vm/watermark_scale_factor /proc/sys/vm/min_free_kbytes; do echo "$f: $(cat $f 2>/dev/null)"; done
  for p in $(pidof dev.idroid.panel libgpuhost.so); do echo "$p $(cat /proc/$p/comm) adj $(cat /proc/$p/oom_score_adj)"; done
  # 只有进程还在时才有：内存分组的上限和被杀计数（新旧两种目录）
  for p in $(pidof dev.idroid.panel libgpuhost.so); do
    echo "== $p 分组"; cat /proc/$p/cgroup
    g=$(sed -n 's/^0:://p' /proc/$p/cgroup); m=$(sed -n 's/^[0-9]*:memory://p' /proc/$p/cgroup)
    for f in /sys/fs/cgroup$g/memory.current /sys/fs/cgroup$g/memory.max /sys/fs/cgroup$g/memory.high /sys/fs/cgroup$g/memory.events /sys/fs/cgroup$g/memory.events.local /dev/memcg$m/memory.usage_in_bytes /dev/memcg$m/memory.limit_in_bytes /dev/memcg$m/memory.oom_control; do [ -r "$f" ] && echo "$f: $(cat "$f")"; done
  done
  for f in /proc/buddyinfo /proc/pagetypeinfo /sys/block/zram0/mm_stat /sys/block/zram0/io_stat; do echo "== $f"; cat $f; done
  ps -A -o PID,RSS,NAME | sort -k2,2nr | head -n 30; } > "$O/memory.txt" 2>/dev/null
cat /proc/zoneinfo > "$O/zoneinfo.txt" 2>/dev/null
tail -n 80 /data/local/tmp/idroid-boost.log > "$O/boost.log"; tail -n 60 /data/local/tmp/idroid-thermal.log > "$O/thermal.log"
tail -n 400 $F/gpu-host.log > "$O/gpu-host.log" 2>/dev/null; tail -n 1500 $F/ikernel.log > "$O/ikernel.log" 2>/dev/null
echo "已保存到 $O；内核杀进程记录 $(grep -c -i -E 'Out of memory|oom-kill:' "$O/dmesg.oom") 条"
