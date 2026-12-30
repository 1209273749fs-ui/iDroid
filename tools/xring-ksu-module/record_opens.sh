#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Records what holds a frame while apps open and close, with the phone's own tools, in two parts
# of 20 s: which thread runs, waits or is not given a CPU (perfetto), then where the drawing
# process spends its CPU time (simpleperf). Reads only; changes no setting. Run as root:
#   sh record_opens.sh DIR
OUT="${1:?usage: sh record_opens.sh DIR}"
SECS=20
mkdir -p "$OUT" || exit 1
TRACE=/data/misc/perfetto-traces/idroid-opens.pftrace

PID="$(pidof libgpuhost.so | awk '{print $1}')"
[ -n "$PID" ] || { echo "没有找到 iDroid 的显卡进程，请先打开 iDroid"; exit 1; }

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

echo "第 2 段：继续交替打开，再 $SECS 秒"
awk '{print "boot_s", $1}' /proc/uptime >> "$OUT/record_times.txt"
DATA="$OUT/opens.perf"
simpleperf record -p "$PID" -e cpu-clock -f 1000 --call-graph fp --duration "$SECS" \
  -o "$DATA" > "$OUT/simpleperf.txt" 2>&1
if [ -s "$DATA" ]; then
  simpleperf report -i "$DATA" --sort comm,dso,symbol --percent-limit 0.2 > "$OUT/cpu.txt" 2>&1
  simpleperf report -i "$DATA" --sort comm,symbol -g caller --percent-limit 1 > "$OUT/cpu_calls.txt" 2>&1
  rm -f "$DATA"
fi
echo "完成：$OUT"
