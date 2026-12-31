#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 自动上下滑动当前画面，每组的手势完全一样，不改任何设置。
#   sh scroll_test.sh run 目录 编号     滑 30 秒，记下这一段的 iDroid 日志
#   sh scroll_test.sh rec 目录 编号     滑动的同时录 40 秒处理器（record_opens.sh）
HERE=$(cd "$(dirname "$0")" && pwd)
W=$1; D=$2; G=$3
[ -n "$G" ] && [ -d "$D" ] || { echo '用法: sh scroll_test.sh run|rec 目录 编号'; exit 1; }
# 屏幕当前宽高（横竖屏都对）
set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' ')
[ "${1:-0}" -gt 0 ] && [ "${2:-0}" -gt 0 ] || { echo "读不到屏幕大小"; exit 1; }
X=$(($1 / 2)); LOW=$(($2 * 70 / 100)); HIGH=$(($2 * 35 / 100))
RUN=""
stop() { [ -n "$RUN" ] && kill "$RUN" 2>/dev/null; RUN=""; }
trap 'stop; exit 1' INT TERM HUP
trap stop EXIT
swipes() {  # 往上 4 次、往下 4 次，每次松手后让它自己滑 0.6 秒
  while :; do
    for i in 1 2 3 4; do input swipe $X $LOW $X $HIGH 150; sleep 0.6; done
    for i in 1 2 3 4; do input swipe $X $HIGH $X $LOW 150; sleep 0.6; done
  done
}
echo "开始自动滑动，期间不要碰屏幕"
case "$W" in
  run) sh "$HERE/open_cycle.sh" begin "$D" "$G" || exit 1
       swipes & RUN=$!
       sleep 30; stop; sleep 1
       sh "$HERE/open_cycle.sh" end "$D" "$G" ;;
  rec) swipes & RUN=$!
       sh "$HERE/record_opens.sh" "$D/$G"; stop ;;
  *) echo "第一个词只能是 run 或 rec"; exit 1 ;;
esac
