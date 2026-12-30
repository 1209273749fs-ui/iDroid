#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 每约 0.05 秒记一次显卡和内存的频率、显卡下限，共 秒数 秒。只读。
#   sh sample_clocks.sh 输出文件 秒数
OUT=${1:?用法: sh sample_clocks.sh 输出文件 秒数}; SECS=${2:-20}
D=/sys/class/devfreq
echo "uptime core core_min top ddr" > "$OUT"
read -r up x < /proc/uptime; end=$((${up%.*} + SECS))
while read -r up x < /proc/uptime && [ "${up%.*}" -lt "$end" ]; do
  a=0; b=0; c=0; d=0
  read -r a < $D/gpufreq_core/cur_freq; read -r b < $D/gpufreq_core/min_freq
  read -r c < $D/gpufreq_top/cur_freq; read -r d < $D/ddr_devfreq/cur_freq
  echo "$up ${a%??????} ${b%??????} ${c%??????} ${d%??????}"
  sleep 0.05
done >> "$OUT" 2>/dev/null
