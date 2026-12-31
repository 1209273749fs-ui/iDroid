#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 查 v2.0.8 的软件主线程为什么没有用上 8、9 号处理器。每一步改动最多 3 秒，做完立即还原。
#   sh probe_cores.sh 目录        （App Store 在最前面时运行，约 1 分钟）
D=$1; [ -d "$D" ] || { echo '用法: sh probe_cores.sh 目录'; exit 1; }
OUT=$D/cores.txt; : > "$OUT"
say() { echo "$*" | tee -a "$OUT"; }
mask() { sed -n 's/^Cpus_allowed:[^0-9a-f]*//p' "/proc/$1/status" 2>/dev/null; }
where() { say "  $2: 允许 $(sed -n 's/^Cpus_allowed_list:[^0-9]*//p' "/proc/$1/status") 正在 $(sed 's/.*) //' "/proc/$1/stat" | cut -d' ' -f37) 号"; }
CS=/dev/cpuset; T=""; OLD=""; HOME_CS=""
undo() {
  [ -n "$T" ] || return
  [ -n "$HOME_CS" ] && echo "$T" > "$HOME_CS/tasks" 2>/dev/null
  [ -d $CS/idroid_probe ] && rmdir $CS/idroid_probe 2>/dev/null
  [ -n "$OLD" ] && taskset -p "$OLD" "$T" > /dev/null 2>&1
  T=""; HOME_CS=""
}
trap 'undo; exit 1' INT TERM HUP
trap undo EXIT
watch() { where "$1" "马上"; sleep 0.1; where "$1" "0.1 秒"; sleep 0.9; where "$1" "1 秒"; sleep 2; where "$1" "3 秒"; }
probe() {  # 名字 线程号
  T=$2; OLD=$(mask "$T" | tr -d ,)
  [ -n "$OLD" ] || { say "$1 $T: 读不到，跳过"; T=""; return; }
  say "== $1 线程 $T（$(cat "/proc/$T/comm")）原来的范围 $OLD"
  grep -E 'cpuset|^0:' "/proc/$T/cgroup" | tee -a "$OUT"
  for m in 300 200 f0; do
    say " 用 taskset 申请 $m: $(taskset -p $m "$T" 2>&1 | tr '\n' ' ')"; watch "$T"
    taskset -p "$OLD" "$T" > /dev/null 2>&1
  done
  c=$(sed -n 's/^[0-9]*:cpuset://p' "/proc/$T/cgroup" | head -n 1)
  if [ -n "$c" ] && [ -f "$CS$c/tasks" ] && mkdir $CS/idroid_probe 2>/dev/null; then
    HOME_CS=$CS${c%/}
    cat $CS/mems > $CS/idroid_probe/mems; echo 8-9 > $CS/idroid_probe/cpus
    say " 用 cpuset 分组申请 8-9: $(echo "$T" 2>&1 > $CS/idroid_probe/tasks) 分组里有 $(cat $CS/idroid_probe/tasks | tr '\n' ' ')"; watch "$T"
  else
    say " cpuset 分组这一步做不了（$c）"
  fi
  t=$T; undo; where "$t" "还原后"
}
busiest() {  # 进程里除主线程外最忙的线程
  for q in /proc/"$1"/task/*; do
    n=${q##*/}; [ "$n" = "$1" ] || echo "$(sed 's/.*) //' "$q/stat" 2>/dev/null | cut -d' ' -f12) $n"
  done | sort -rn | head -n 1 | cut -d' ' -f2
}
A=$(pgrep -x AppStore | head -n 1); H=$(pgrep -x SpringBoard | head -n 1)
[ -n "$A" ] || { say "App Store 没有在运行"; exit 1; }
say "上限 MHz: $(for c in 0 4 8; do cat /sys/devices/system/cpu/cpu$c/cpufreq/scaling_max_freq; done | tr '\n' ' ') 在线 $(cat /sys/devices/system/cpu/online)"
say "各线程范围（App Store）:"
for q in /proc/"$A"/task/*; do echo "$(sed -n 's/^Cpus_allowed_list:[^0-9]*//p' "$q/status") $(cat "$q/comm")"; done 2>/dev/null | sort | uniq -c | tee -a "$OUT"
probe "软件主线程" "$A"
probe "软件工作线程" "$(busiest "$A")"
[ -n "$H" ] && probe "桌面主线程" "$H"
say "系统里和处理器安排有关的模块: $(cut -d' ' -f1 /proc/modules | grep -iE 'sched|walt|game|boost|perf|cpuset|affin|xr' | tr '\n' ' ')"
dmesg 2>/dev/null | grep -iE 'affinity|cpus_allowed|bind.*cpu' | tail -n 20 >> "$OUT"
say "完成"
