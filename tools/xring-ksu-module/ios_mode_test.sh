#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# “iOS 模式”的自动测试（root）。不碰账号和数据，不改设置。
#   sh ios_mode_test.sh kill 目录 编号    只结束 iDroid 应用进程（模拟被系统杀掉），60 秒后再打开
#   sh ios_mode_test.sh away 目录 编号    回到安卓 6 分钟，看 iOS 用多少处理器，再回来
#   sh ios_mode_test.sh stop 目录 编号    强行停止：iOS 必须跟着结束
#   sh ios_mode_test.sh again 目录 编号   强行停止后马上打开：必须是重新开机的 iOS
P=dev.idroid.panel; F=/data/data/$P/files/duo
W=$1; D=$2; G=$3
[ -n "$G" ] && [ -d "$D" ] || { echo '用法: sh ios_mode_test.sh kill|away|stop|again 目录 编号'; exit 1; }
O=$D/$G.mode; : > "$O"
say() { echo "$*" | tee -a "$O"; }
own() { ls -d /sys/fs/cgroup/apps/uid_*/ios /sys/fs/cgroup/uid_*/ios 2>/dev/null | head -n 1; }
# iOS 的第一个进程（launchd）：编号和出生时刻，两样都一样才是同一次开机
first() {
  g=$(own); [ -n "$g" ] || return
  for p in $(cat "$g/cgroup.procs"); do
    case "$(readlink /proc/$p/exe)" in */libikernel.so*) echo "$(sed 's/.*) //' /proc/$p/stat | cut -d' ' -f20) $p" ;; esac
  done 2>/dev/null | sort -n | head -n 1
}
main() { pidof $P | tr ' ' '\n' | while read -r p; do [ "$(tr '\0' ' ' < /proc/$p/cmdline | tr -d ' ')" = $P ] && echo $p; done; }
used() { awk '/^usage_usec/ {printf "%d", $2 / 10000}' "$(own)/cpu.stat"; }  # 百分之一秒
open() { am start -n $P/.MainActivity >/dev/null 2>&1; }
look() {
  say "== $1 $(date '+%H:%M:%S') uptime $(cut -d. -f1 /proc/uptime)"
  say "app $(main) launchd $(first) ios_processes $(cat "$(own)/cgroup.procs" 2>/dev/null | wc -l) avail_kb $(awk '/^MemAvailable:/ {print $2}' /proc/meminfo)"
  a=$(main); [ -n "$a" ] && say "app_group $(tr '\n' ' ' < /proc/$a/cgroup)"
  f=$(first); f=${f#* }; [ -n "$f" ] && say "ios_group $(tr '\n' ' ' < /proc/$f/cgroup) $(tr '\n' ' ' < "$(own)/cgroup.events")"
}
L0=$(wc -l < $F/session.log 2>/dev/null || echo 0); B0=$(wc -l < /data/local/tmp/idroid-boost.log)
look 之前
F0=$(first)
[ -n "$F0" ] || { say "结果 $W 不合格：iOS 没有自己的进程组"; exit 1; }
case "$W" in
  kill)
    a=$(main); [ -n "$a" ] || { say "结果 kill 不合格：iDroid 没有在运行"; exit 1; }
    kill -9 $a; sleep 60; look "应用没了 60 秒后"; F1=$(first)
    screencap -p "$D/$G.1.png"; open; sleep 6; screencap -p "$D/$G.2.png"; sleep 14; look 再打开后; screencap -p "$D/$G.3.png"
    F2=$(first)
    if [ "$F0" = "$F1" ] && [ "$F0" = "$F2" ]; then say "结果 kill 合格：是同一个 iOS，没有重新开机"; else say "结果 kill 不合格：[$F0] [$F1] [$F2]"; fi ;;
  away)
    input keyevent KEYCODE_HOME; sleep 5
    case "$(dumpsys activity activities | grep -m1 -E 'topResumedActivity|mResumedActivity')" in *$P*) say "提示：没有回到安卓，画面还在 iDroid" ;; esac
    u0=$(used); sleep 20; u1=$(used); say "刚离开 20 秒：平均占一个核的 $(((u1 - u0) / 20))%"
    sleep 35; look 离开一分钟
    u0=$(used); sleep 300; u1=$(used); say "放慢后 300 秒：平均占一个核的 $(((u1 - u0) / 300))%"
    look 回来之前; F1=$(first); open; sleep 1; u0=$(used); sleep 9; u1=$(used); look "回来 10 秒后"; screencap -p "$D/$G.1.png"
    say "回来头 10 秒：平均占一个核的 $(((u1 - u0) / 9))%"
    if [ "$F0" = "$(first)" ]; then say "结果 away 合格：是同一个 iOS"; else say "结果 away 不合格：iOS 重新开机了"; fi ;;
  stop)
    am force-stop $P; n=0
    while [ $n -lt 30 ] && [ "$(cat "$(own)/cgroup.procs" 2>/dev/null | wc -l)" -gt 0 ]; do sleep 1; n=$((n + 1)); done
    left=$(cat "$(own)/cgroup.procs" 2>/dev/null | wc -l)
    look "强行停止 $n 秒后"
    [ "$left" = 0 ] && say "结果 stop 合格：$n 秒内全部结束" || say "结果 stop 不合格：还剩 $left 个进程" ;;
  again)
    am force-stop $P; open; sleep 45; look "强行停止后马上打开"; F1=$(first)
    if [ -n "$F1" ] && [ "$F0" != "$F1" ]; then say "结果 again 合格：是重新开机的 iOS"; else say "结果 again 不合格：[$F0] [$F1]"; fi ;;
esac
{ echo "== session.log"; tail -n +$((L0 + 1)) $F/session.log 2>/dev/null || tail -n 5 $F/session.log
  echo "== idroid-boost.log"; tail -n 25 /data/local/tmp/idroid-boost.log; } >> "$O"
tail -n 1 "$O" >/dev/null; grep "^结果" "$O"
