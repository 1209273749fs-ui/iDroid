#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 小红书长时间看视频为什么烫。每条命令前，把手机停在它要求的画面上（root）：
#   sh video_heat.sh long     小红书里点开一个视频，全屏正在播放。录 10 分钟，每 40 秒自动滑到下一个
#   sh video_heat.sh loop     停在一个视频上让它循环播放，录 1 分钟
#   sh video_heat.sh paused   同一个视频点一下暂停，录 1 分钟
#   sh video_heat.sh soft     关掉硬件解码，重新打开 iDroid；然后回到同一个视频
#   sh video_heat.sh softloop 同一个视频循环播放，录 1 分钟
#   sh video_heat.sh end      全部还原，打包
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; D=/data/local/tmp/video_heat; OUT=/sdcard/Download/video_heat.tgz
[ "$(id -u)" = 0 ] || { echo "要用 root 运行：su -mm -c 'sh $HERE/video_heat.sh …'"; exit 1; }
mkdir -p $D
warmth() { dumpsys battery 2>/dev/null | awk '$1 == "temperature:" { print $2; exit }'; }
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || { echo "【停】iDroid 不在屏幕最前面，先回到 iOS 再运行"; exit 1; }; }
# 机身各处的温度，看是哪里在热
zones() { for z in /sys/class/thermal/thermal_zone*; do echo "$1 $(cat $z/type 2>/dev/null) $(cat $z/temp 2>/dev/null)"; done >> $D/zones.txt 2>/dev/null; }
# $1 方式 $2 编号 $3 秒数。录完核对小红书真的在跑
rec() {
  front; rm -f $D/$2.*; m=$(wc -l < $F/ikernel.log); zones $2
  sh heat_test.sh "$1" $D "$2" "$3" || exit 1
  tail -n +$((m + 1)) $F/ikernel.log | grep -a 'video session' | sed 's/^[0-9TZ:. -]*//' | sort | uniq -c > $D/$2.sessions; cat $D/$2.sessions
  awk '$1 == 1 && index($4, "discover") { ok = 1 } END { exit !ok }' $D/$2.cpu || echo "【注意】$2 录的时候没看到小红书（discover）在运行，看截图确认，不对就重做"
  screencap -p $D/$2.png
}
case $1 in
  long) command -v simpleperf >/dev/null || echo "没有 simpleperf，只录功率和线程"
     { settings get system screen_brightness; settings get system screen_brightness_mode; dumpsys audio 2>/dev/null | grep -A3 -m1 STREAM_MUSIC; } > $D/state.txt 2>&1
     cat /proc/net/dev > $D/net0; for i in 1 2 3 4 5; do
       w=$(warmth); [ "${w:-0}" -lt 460 ] || { echo "【停】电池 $((w / 10)) 度，太烫，不再往下录。已录的有效，写清楚录了几段"; break; }
       echo "第 $i 段，共 5 段，每段 2 分钟"; PERF=4 rec watch V1_$i 116
     done; cat /proc/net/dev > $D/net1; zones 结束; for i in 1 2 3 4 5; do [ -s $D/V1_$i.sum ] && echo "V1_$i $(cat $D/V1_$i.sum)"; done;;
  loop) rec still V2 60;;
  paused) rec still V3 60;;
  soft) front; : > $D/was; [ -e $F/video.off ] && echo had > $D/was; : > $F/video.off; chmod 644 $F/video.off
     am force-stop $P </dev/null >/dev/null 2>&1; sleep 12; l=$(wc -l < $F/session.log); am start -n $P/.MainActivity </dev/null >/dev/null 2>&1
     n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log | grep -q shown && break; sleep 1; n=$((n + 1)); done
     [ $n -lt 150 ] || echo "【停】2 分半了 iOS 桌面还没出来，看一下屏幕，把看到的写下来"
     echo "硬件解码已关。等 2 分钟让后台忙完，再回到同一个视频，然后运行 softloop";;
  softloop) [ -e $F/video.off ] || { echo "先运行 soft"; exit 1; }; rec still V4 60;;
  end) [ -e $D/was ] && { [ -s $D/was ] || rm -f $F/video.off; rm -f $D/was; }
     for g in V1_1 V1_2 V1_3 V1_4 V1_5 V2 V3 V4; do [ -s $D/$g.sum ] && echo "$g $(cat $D/$g.sum)" || echo "$g 没测"; done | tee $D/check.txt
     tar -czf $OUT -C /data/local/tmp --exclude='*.png' video_heat && echo "打包好了（不含截图）：$OUT"
     echo "强行停止 iDroid 再打开一次，硬件解码就恢复了";;
  *) sed -n 's/^#   //p' "$0";;
esac
