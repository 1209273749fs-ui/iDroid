#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# As root: samples the GPU memory of iDroid's GPU host and MemAvailable every 5 s into OUT, until
# killed. Reads only. Android's `dumpsys gpu --gpumem` names processes by PID alone.
#   sh sample_mem.sh OUT &
OUT=$1
[ -n "$OUT" ] || { echo "用法: sh sample_mem.sh 输出文件"; exit 1; }
echo "monotonic_s gpuhost_bytes global_bytes mem_available_kb" > "$OUT"
while :; do
  pid=$(pidof libgpuhost.so)
  pid=${pid%% *}
  up=$(cut -d' ' -f1 /proc/uptime)
  avail=$(awk '/^MemAvailable:/ {print $2}' /proc/meminfo)
  dumpsys gpu --gpumem 2>/dev/null | awk -v pid="$pid" -v up="$up" -v avail="$avail" '
    /^Global total/ { all = $NF }
    pid != "" && $1 == "Proc" && $2 == pid { host = $NF }
    END { print up, (host == "" ? "-" : host), (all == "" ? "-" : all), avail }' >> "$OUT"
  sleep 5
done
