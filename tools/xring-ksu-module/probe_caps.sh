#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Who keeps the CPU clusters' tops low: reads only, writes nothing but its own report.
# scaling_max_freq shows the tightest request; a module that saved a lowered one and writes
# it back would show the same number in its saved file (docs: HANDOFF, "powermod").
OUT=${1:-/sdcard/Download/idroid-caps.txt}
W=/data/local/tmp/xring_powermod
{
  echo "== CPU"
  for p in /sys/devices/system/cpu/cpufreq/policy*; do
    echo "${p##*/} gov=$(cat $p/scaling_governor) min=$(cat $p/scaling_min_freq) cur=$(cat $p/scaling_cur_freq) max=$(cat $p/scaling_max_freq) hw=$(cat $p/cpuinfo_max_freq)"
  done
  echo "== GPU"
  for d in /sys/class/devfreq/gpufreq_*; do
    [ -r "$d/max_freq" ] && echo "${d##*/} min=$(cat $d/min_freq) cur=$(cat $d/cur_freq) max=$(cat $d/max_freq)"
  done
  echo "== uclamp"
  for k in min max; do echo "top-app $k=$(cat /dev/cpuctl/top-app/cpu.uclamp.$k)"; done
  echo "== saved by powermod"
  grep -E "scaling_|gpufreq|uclamp" "$W/orig.freqs"
  echo "== who writes them, of the scripts run at the start"
  grep -nHE "scaling_|gpufreq|uclamp|hispeed|devfreq|l3|L3" /data/adb/service.d/* /data/adb/modules/*/service.sh /data/adb/idroid-xring-boost/*.sh 2>/dev/null | cut -c1-240
  echo "== running"
  for n in dshboost idroid-boostd.sh powermod.sh dshperf.sh; do echo "$n: $(pgrep -f "$n" | wc -l)"; done
  echo "mi_thermald: $(getprop init.svc.mi_thermald)"
  echo "speed_mode: $(settings get system speed_mode)"
  echo "== cooling in force"
  for c in /sys/class/thermal/cooling_device*; do
    s=$(cat $c/cur_state 2>/dev/null); [ "${s:-0}" != 0 ] && echo "$(cat $c/type) $s of $(cat $c/max_state)"
  done
  echo "== powermod log, its lines about limits"
  grep -aE "上限|快照|性能模式" "$W/powermod.log" | tail -n 30
  echo "== dshboost"
  cat /data/local/tmp/dshboost.conf; tail -n 5 /data/local/tmp/dshboost.log
} > "$OUT" 2>&1
echo "完成：$OUT"
