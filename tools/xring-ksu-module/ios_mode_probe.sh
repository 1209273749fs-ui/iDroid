#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 只读：iDroid 的进程归安卓哪一组管、能用哪些处理器，安卓自己的程序各占多少内存。
# 给以后的“iOS 模式”用。不改任何设置。
#   sh ios_mode_probe.sh 目录 编号
D=$1; G=$2
[ -n "$G" ] && [ -d "$D" ] || { echo '用法: sh ios_mode_probe.sh 目录 编号'; exit 1; }
U=$(stat -c %u /data/data/dev.idroid.panel)
{
  echo "uptime $(cut -d. -f1 /proc/uptime)"
  dumpsys activity activities 2>/dev/null | grep -m1 -E 'topResumedActivity|mResumedActivity' | grep -o 'u0 [^ /}]*'
  n=0
  for p in $(ps -o PID= -u "$U"); do
    [ -r "/proc/$p/status" ] || continue
    n=$((n + 1))
    [ $n -le 12 ] || case "$(cat "/proc/$p/comm" 2>/dev/null)" in SpringBoard|backboardd|AppStore|libgpuhost.so|launchd) ;; *) continue ;; esac
    echo "pid $p $(cat "/proc/$p/comm") adj $(cat "/proc/$p/oom_score_adj") cpus $(sed -n 's/^Cpus_allowed_list:[^0-9]*//p' "/proc/$p/status") group $(tr '\n' ' ' < "/proc/$p/cgroup")"
  done
  echo "idroid_processes $n"
  for s in top-app foreground background restricted; do echo "cpuset $s $(cat /dev/cpuset/$s/cpus 2>/dev/null)"; done
  grep -E '^(MemFree|MemAvailable|SwapFree|Mlocked):' /proc/meminfo
  dumpsys -t 40 meminfo 2>/dev/null | sed -n '/Total PSS by process/,/Total PSS by OOM/p' | head -n 45
} > "$D/$G.probe" 2>&1
echo "已记录 $G：$(grep idroid_processes "$D/$G.probe")"
