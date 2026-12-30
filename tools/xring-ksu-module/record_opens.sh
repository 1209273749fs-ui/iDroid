#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Records what holds a frame while apps open and close, with the phone's own tools, in two parts
# of 20 s: which thread runs, waits or is not given a CPU (perfetto), then what code every process
# spends its CPU time in (simpleperf; addresses and names of code, no data). Reads only; changes no setting. Run as root:
#   sh record_opens.sh DIR
OUT="${1:?usage: sh record_opens.sh DIR}"
SECS=20
mkdir -p "$OUT" || exit 1
TRACE=/data/misc/perfetto-traces/idroid-opens.pftrace

pidof libgpuhost.so > /dev/null || { echo "没有找到 iDroid 的显卡进程，请先打开 iDroid"; exit 1; }

# Whether heat holds a clock down: every cooling device that is on.
cooling() {
  for c in /sys/class/thermal/cooling_device*; do
    n=$(cat "$c/cur_state" 2>/dev/null)
    [ "${n:-0}" != 0 ] && echo "$1 $(cat "$c/type" 2>/dev/null) $n/$(cat "$c/max_state" 2>/dev/null)"
  done
  for d in /sys/class/devfreq/*; do
    [ -r "$d/max_freq" ] && echo "$1 devfreq ${d##*/} may $(cat "$d/min_freq" 2>/dev/null)-$(cat "$d/max_freq") now $(cat "$d/cur_freq" 2>/dev/null)"
  done
}
cooling before > "$OUT/cooling.txt"

echo "第 1 段：现在开始交替打开照片和 App Store，持续 $SECS 秒"
awk '{print "boot_s", $1}' /proc/uptime > "$OUT/record_times.txt"
perfetto --txt -c - -o "$TRACE" > "$OUT/perfetto.txt" 2>&1 <<EOF
buffers { size_kb: 131072 fill_policy: DISCARD }
duration_ms: $((SECS * 1000))
data_sources { config { name: "linux.ftrace" ftrace_config {
  ftrace_events: "sched/sched_switch"
  ftrace_events: "sched/sched_waking"
  ftrace_events: "sched/sched_blocked_reason"
  ftrace_events: "power/cpu_frequency"
  ftrace_events: "power/gpu_frequency"
  ftrace_events: "power/gpu_work_period"
  ftrace_events: "thermal/cdev_update"
  ftrace_events: "thermal/thermal_temperature"
  compact_sched { enabled: true }
} } }
data_sources { config { name: "linux.process_stats"
  process_stats_config { scan_all_processes_on_start: true } } }
EOF
if [ -s "$TRACE" ]; then
  gzip -c "$TRACE" > "$OUT/opens.pftrace.gz"
  rm -f "$TRACE"
else
  echo "第 1 段没有录到，原因在 perfetto.txt，继续第 2 段"
fi

cooling after >> "$OUT/cooling.txt"
echo "第 2 段：继续交替打开，再 $SECS 秒"
awk '{print "boot_s", $1}' /proc/uptime >> "$OUT/record_times.txt"
DATA="$OUT/opens.perf"
simpleperf record -a -e cpu-clock -f 500 --call-graph fp --duration "$SECS" \
  -o "$DATA" > "$OUT/simpleperf.txt" 2>&1
if [ -s "$DATA" ]; then
  simpleperf report -i "$DATA" --sort comm,dso,symbol --percent-limit 0.05 > "$OUT/cpu.txt" 2>&1
  gzip -f "$DATA"
fi
echo "完成：$OUT"
