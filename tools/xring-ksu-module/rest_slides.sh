#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 停在 iOS 桌面运行：停 8 秒、滑一页，来回共 8 轮，同时记显卡频率。结果和 open_cycle.sh 一样取出。
#   sh rest_slides.sh 目录 组名
D=$1; G=$2; HERE=${0%/*}; [ "$HERE" = "$0" ] && HERE=.
[ -n "$G" ] && [ -d "$D" ] || { echo '用法: sh rest_slides.sh 目录 组名'; exit 1; }
set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' ')
W=$1; H=$2
[ "${W:-0}" -gt 0 ] && [ "${H:-0}" -gt 0 ] || { echo "读不到屏幕大小"; exit 1; }
[ -e /data/adb/idroid-gpu-touch ] && echo on > "$D/$G.touch" || echo off > "$D/$G.touch"
sh "$HERE/open_cycle.sh" begin "$D" "${G}2" || exit 1
sh "$HERE/sample_clocks.sh" "$D/$G.clocks" 74 &
Y=$((H * 80 / 100)); L=$((W * 25 / 100)); R=$((W * 75 / 100))
: > "$D/$G.slides"
for i in 1 2 3 4 5 6 7 8; do
  sleep 8
  cut -d' ' -f1 /proc/uptime >> "$D/$G.slides"
  if [ $((i % 2)) = 1 ]; then input swipe $R $Y $L $Y 180; else input swipe $L $Y $R $Y 180; fi
done
sleep 2
wait
sh "$HERE/open_cycle.sh" end "$D" "${G}2"
