#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.1.5：哔哩哔哩开硬件解码还黑不黑；看视频时是谁让屏幕每秒画 120 次（root）。
#   sh video_who.sh            做下一步；做完它说的事，再运行同一条，直到“全部完成”
#   sh video_who.sh skip "原因"  这一步实在做不了
#   sh video_who.sh end        中途不想做了：全部还原、打包
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; D=/data/local/tmp/v2.1.5; OUT=/sdcard/Download/v2.1.5_result.tar.gz
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/video_who.sh'"; exit 1; }
mkdir -p $D; N=$(cat $D/step 2>/dev/null || echo 0)
infront() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/"; }
front() { infront || { echo "【停】iDroid 不在屏幕最前面，先回到 iOS 再运行"; exit 1; }; }
warmth() { dumpsys battery 2>/dev/null | awk '$1 == "temperature:" { print $2; exit }'; }
# 重新打开 iOS，再等后台忙完
restart() {
  am force-stop $P </dev/null >/dev/null 2>&1; sleep 12; l=$(wc -l < $F/session.log 2>/dev/null || echo 0)
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1; echo "正在重新打开 iDroid，连等后台忙完约 3 分钟，不要打断……"
  n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
  [ $n -lt 150 ] || { echo "【停】2 分半了 iOS 桌面还没出来。写下屏幕上看到的，运行 sh video_who.sh end"; exit 1; }
  sleep "${1:-90}"
}
# $1 编号 $2 秒数 $3 应该在播的软件（进程名）
rec() {
  front; w=$(warmth); [ "${w:-0}" -lt 440 ] || { echo "【停】电池 $((w / 10)) 度，放凉到 38 度以下再运行同一条命令"; exit 1; }
  rm -f $D/$1.*; m=$(wc -l < $F/ikernel.log); PERF=4; export PERF; sh heat_test.sh still $D "$1" "$2" || exit 1
  # 解码会话在开始录之前就建好了，从这次开机算起；谁在提交画面只算录的这一段
  { grep -a 'video session' $F/ikernel.log; tail -n +$((m + 1)) $F/ikernel.log | grep -aE 'transactions to the compositor|swap rhythm'; } | sed 's/^[0-9TZ:. -]*ikernel: //' > $D/$1.who
  cp $F/ikernel.log $D/$1.ikernel.log
  screencap -p $D/$1.png
  awk -v p="$3" '$1 == 1 && $2 >= 3 && index($4, p) { ok = 1 } END { exit !ok }' $D/$1.cpu || { rm -f $D/$1.*; echo "【作废】录的时候 $3 没在运行。重新放视频，再运行同一条命令"; exit 1; }
  grep -a 'transactions' $D/$1.who | sort | uniq -c | sort -rn | head -n 6
}
say() {
  echo; echo "======== 第 $((N + 1)) 步，共 4 步。现在请你做 ========"
  case $N in
  0|1) echo "打开哔哩哔哩，$( [ $N = 0 ] && echo "放任意一个 2 分钟以上的普通横屏视频，记住标题" || echo "放刚才那个视频")，进度条拖回开头，不要全屏，确认在播放。";;
  2) echo "打开小红书，点开一个 2 分钟以上的竖屏视频（右下角能看到时长；记住作者和标题开头），从头播放。";;
  3) echo "回到小红书里刚才那个视频，从头播放。";;
  esac
  echo "做完运行：su -mm -c 'sh $HERE/video_who.sh'（超时设 8 分钟）"
}
finish() {
  rm -f $F/video.on $F/refresh.half; cp $F/ikernel.log $F/gpu-host.log $F/session.log $D/ 2>/dev/null
  { for g in H1 H0 W1 W2; do [ -s $D/$g.sum ] && echo "$g $(cat $D/$g.sum)" || echo "$g 没测"; done
    for g in H1 H0 W1 W2; do [ -s $D/$g.who ] || continue; echo "== $g 谁在提交画面、画了几帧、解码会话"; grep -aE 'transactions|video session' $D/$g.who | sort | uniq -c | sort -rn | head -n 14; grep -a 'the display:' $D/$g.gpu | tail -n 2; done
    echo "== 软件自己有没有声明要高刷（1 是写了，0 是没写）"; cat $D/keys.txt 2>/dev/null; cat $D/skipped 2>/dev/null; } | tee $D/check.txt
  tar -czf $OUT -C /data/local/tmp --exclude='*.png' v2.1.5 2>/dev/null && echo "打包好了（不含截图）：$OUT"
  echo 9 > $D/step; am force-stop $P </dev/null >/dev/null 2>&1; sleep 12; am start -n $P/.MainActivity </dev/null >/dev/null 2>&1
  echo "======== 全部完成 ======== iDroid 已按平时的设置重新打开"
}
after() { # 录完第 N 步，换到下一步要的设置
  case $N in
  0) rm -f $F/video.on; restart;;
  2) : > $F/refresh.half; chmod 644 $F/refresh.half; restart;;
  3) finish; exit 0;;
  esac
  N=$((N + 1)); echo $N > $D/step; say
}
case $1 in
  end) finish; exit 0;;
  skip) [ -e $D/ready ] && [ "$N" -lt 4 ] && [ -n "$2" ] || { echo '用法：sh video_who.sh skip "原因"（做过第一次准备之后）'; exit 1; }; echo "第 $((N + 1)) 步没测：$2" >> $D/skipped; after; exit 0;;
esac
[ "$N" -lt 4 ] || { echo "已经全部完成，结果在 $OUT"; exit 0; }
if [ ! -e $D/ready ]; then
  : > $F/video.on; chmod 644 $F/video.on
  for a in $F/root/private/var/containers/Bundle/Application/*/*.app; do
    case ${a##*/} in discover.app|bili*.app) k=0; grep -qa CADisableMinimumFrameDurationOnPhone "$a/Info.plist" && k=1; echo "${a##*/} $k";; esac; done > $D/keys.txt
  restart; : > $D/ready; say; exit 0
fi
case $N in
  0) rec H1 30 bili;;
  1) rec H0 30 bili;;
  2) rec W1 60 discover;;
  3) rec W2 60 discover;;
esac
set -- H1 H0 W1 W2; shift $N; echo "截图：$D/$1.png，看视频画面正不正常"
after
