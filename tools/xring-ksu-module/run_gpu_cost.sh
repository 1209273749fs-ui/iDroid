#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs gpu-cost three times with the GPU's clocks before and after each. Changes no setting.
# su -mm -c "sh run_gpu_cost.sh"
cd "$(dirname "$0")" || exit 1
OUT=${1:-/sdcard/Download/gpu_cost.txt}
BIN=/data/local/tmp/idroid-gpu-cost
cp gpu-cost "$BIN" && chmod 755 "$BIN" || exit 1
clocks() {
  for c in gpufreq_core gpufreq_top ddr_devfreq; do
    f=$(ls -d /sys/class/devfreq/*"$c"* 2>/dev/null | head -1)
    [ -n "$f" ] && echo "$c $(cat "$f/cur_freq") from $(cat "$f/min_freq") to $(cat "$f/max_freq")"
  done
}
{
  echo "gpu-cost $(date '+%F %T')  screen: $(dumpsys activity activities 2>/dev/null | grep -m1 -E 'ResumedActivity' | tr -s ' ')"
  for run in 1 2 3; do
    echo "== run $run"; clocks
    "$BIN" & pid=$!
    while kill -0 $pid 2>/dev/null; do cat /sys/class/devfreq/*gpufreq_core*/cur_freq /sys/class/devfreq/*gpufreq_top*/cur_freq 2>/dev/null | tr '\n' ' '; sleep 0.5; done > "$BIN.clocks"
    wait $pid; echo "exit $?"
    echo "clocks while it ran (core top, every 0.5 s): $(cat "$BIN.clocks")"
    clocks; sleep 5
  done
  echo "end of file"
} > "$OUT" 2>&1
rm -f "$BIN" "$BIN.clocks"
if [ "$(grep -c '^done: 21 cases' "$OUT")" = 3 ] && ! grep -q '^FAILED' "$OUT"; then echo "通过：三遍都跑完，结果在 $OUT"; else echo "没通过：把 $OUT 原样发回，不要写结论"; fi
