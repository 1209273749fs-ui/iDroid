#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 在应用商店详情页里自动上下滑动，每段 12 秒，交替抬高显卡“公共时钟”的下限，看每帧是否变快。
# 只抬下限、不动上限；每段结束就还原，中途停止（Ctrl-C、被结束）也会还原。
#   sh scroll_clocks.sh 目录
OUT=${1:?用法: sh scroll_clocks.sh 目录}
D=${DEVFREQ:-/sys/class/devfreq}/gpufreq_top
F=/data/data/dev.idroid.panel/files/duo
[ -w "$D/min_freq" ] || { echo "不能写 $D/min_freq"; exit 1; }
[ -f "$F/ikernel.log" ] || { echo "找不到 iDroid 日志，请用 su -mm 进入 root"; exit 1; }
# 屏幕当前宽高（横竖屏都对）
set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' ')
W=$1; H=$2
[ "${W:-0}" -gt 0 ] && [ "${H:-0}" -gt 0 ] || { echo "读不到屏幕大小"; exit 1; }
X=$((W / 2)); LOW=$((H * 70 / 100)); HIGH=$((H * 35 / 100))
read -r BASE < "$D/min_freq"
RUN=""
restore() { echo "$BASE" > "$D/min_freq"; [ -n "$RUN" ] && kill $RUN 2>/dev/null; RUN=""; }
trap 'restore; exit 1' INT TERM HUP
trap restore EXIT

swipes() {
  while :; do
    input swipe $X $LOW $X $HIGH 150; input swipe $X $LOW $X $HIGH 150
    input swipe $X $HIGH $X $LOW 150; input swipe $X $HIGH $X $LOW 150
  done
}
hold() {  # 系统会很快改回去，所以一直顶住
  while :; do
    read -r now < "$D/min_freq"
    [ "$now" -ge "$1" ] || echo "$1" > "$D/min_freq"
    sleep 0.1
  done
}

n=0
echo "段 下限MHz 起始秒 结束秒 ikernel起行 ikernel止行 显卡起行 显卡止行" > "$OUT/scroll.txt"
for MHZ in 0 748 1593 0 1593 748; do
  n=$((n + 1))
  echo "第 $n 段，共 6 段：公共时钟下限 $MHZ"
  swipes & RUN=$!
  [ "$MHZ" = 0 ] || { hold $((MHZ * 1000000)) & RUN="$RUN $!"; }
  sleep 2  # 等滑动稳定
  read -r a x < /proc/uptime; i=$(wc -l < "$F/ikernel.log"); g=$(wc -l < "$F/gpu-host.log")
  sh "$(dirname "$0")/sample_clocks.sh" "$OUT/scroll$n.clocks" 12
  cat /sys/class/power_supply/battery/current_now /sys/class/power_supply/battery/voltage_now 2>/dev/null | tr '\n' ' ' > "$OUT/scroll$n.power"
  read -r b x < /proc/uptime; j=$(wc -l < "$F/ikernel.log"); h=$(wc -l < "$F/gpu-host.log")
  restore
  echo "$n $MHZ $a $b $i $j $g $h" >> "$OUT/scroll.txt"
  sed -n "$((i + 1)),${j}p" "$F/ikernel.log" > "$OUT/scroll$n.log"
  sed -n "$((g + 1)),${h}p" "$F/gpu-host.log" > "$OUT/scroll$n.gpu.log"
  sleep 6  # 凉一下
done
echo "滑动对照完成，下限已还原到 $((BASE / 1000000)) MHz"
