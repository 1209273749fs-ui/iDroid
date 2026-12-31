#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.1.5：哔哩哔哩开硬件解码还黑不黑；看视频时是谁让屏幕每秒画 120 次（root）。
#   sh video_who.sh            做下一步；做完它说的事，再运行同一条，直到“全部完成”
#   sh video_who.sh skip "原因"  这一步实在做不了
#   sh video_who.sh redo       上一步录的不算，重新准备、重录
#   sh video_who.sh end        中途不想做了：还原成测试前的设置、打包
#   sh video_who.sh new        全部完成以后想再测一轮：旧结果改名留着，从头开始
# 断线、超时、中途停下都不要紧：再运行同一条，它会从这一步的准备重新来。
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; T=/data/local/tmp; D=$T/v2.1.5; OUT=/sdcard/Download/v2.1.5_result.tar.gz
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/video_who.sh'"; exit 1; }
if [ "$1" = new ]; then
  [ "$(cat $D/step 2>/dev/null)" = 9 ] || { echo "上一轮还没完成。继续就不要加 new；不想做了用 end"; exit 1; }
  mv $D $D.$(date +%m%d%H%M%S) || exit 1
fi
mkdir -p $D; N=$(cat $D/step 2>/dev/null || echo 0)
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || { echo "【停】iDroid 不在屏幕最前面，先回到 iOS 再运行"; exit 1; }; }
name() { case $N in 0) echo H1;; 1) echo H0;; 2) echo W1;; 3) echo W2;; esac; }
all_off() { rm -f "${F:?}/video.on" "${F:?}/refresh.half" "${F:?}/video.copy"; }
switch_on() { : > "${F:?}/${1:?}"; chmod 644 "${F:?}/${1:?}"; }
# 强行停止，按这一步要的设置重新打开，等后台忙完，再核对设置真的生效了。全部做完才算准备好
prepare() {
  rm -f "${D:?}/ready"
  am force-stop $P </dev/null >/dev/null 2>&1; sleep 12
  all_off; [ $N = 0 ] && switch_on video.on; [ $N = 3 ] && switch_on refresh.half
  l=$(wc -l < $F/session.log 2>/dev/null || echo 0)
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1; echo "正在按这一步的设置重新打开 iDroid，约 2 分半，不要打断……"
  n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
  [ $n -lt 150 ] || { echo "【停】2 分半了 iOS 桌面还没出来。写下屏幕上看到的，再运行同一条命令；第二次还这样就运行 end"; exit 1; }
  sleep 90
  want='display counts in whole refreshes'; [ $N = 3 ] && want='display beat 240 a second'
  grep -qa "$want" $F/ikernel.log || { echo "【停】刷新节拍不是这一步要的（没有找到 $want）。把 $F/ikernel.log 里带 display 的行原样发回，然后运行 end"; exit 1; }
  has=0; grep -qa 'Android AVC decoder' $F/ikernel.log && has=1
  [ $N != 0 ] && [ $has = 1 ] && { echo "【停】硬件解码应当是关的，日志里却登记了。原样写下，然后运行 end"; exit 1; }
  [ $N = 0 ] && [ $has = 0 ] && echo "【注意】日志里还没看到解码器登记，录完再看"
  : > $D/ready; say
}
# $1 编号 $2 秒数 $3 应该在播的软件（进程名）
rec() {
  front; w=$(dumpsys battery 2>/dev/null | awk '$1 == "temperature:" { print $2; exit }')
  case $w in ''|*[!0-9]*) echo "【停】读不到电池温度，不录。原样写下，再试一次"; exit 1;; esac
  most=440; [ -e $D/hot ] && most=380
  [ $w -lt $most ] || { : > $D/hot; echo "【停】电池 $((w / 10)) 度，放凉到 38 度以下再运行同一条命令（先把视频暂停）"; exit 1; }
  rm -f "${D:?}/hot" "${D:?}/${1:?}".*; PERF=4; export PERF; sh heat_test.sh still $D "$1" "$2" || exit 1
  screencap -p $D/$1.png; cp $F/ikernel.log $D/$1.ikernel.log
  # 会话在开始录之前就建好了，从这次开机算起；谁在提交画面只算录的这一段
  grep -a 'video session' $F/ikernel.log | sed 's/^.*ikernel: //' > $D/$1.sessions
  if ps -A -o NAME 2>/dev/null | grep -q "$3" || awk -v p="$3" '$1 == 1 && index($4, p) { ok = 1 } END { exit !ok }' $D/$1.cpu; then
    awk -v p="$3" '$1 == 1 && $2 >= 3 && index($4, p) { ok = 1 } END { exit !ok }' $D/$1.cpu ||
      echo "【注意】$3 几乎没用处理器。看截图：视频真的在播就算数，写明这一条；没在播就运行 redo"
  else
    mkdir -p $D/void; mv $D/$1.* $D/void/; echo "【作废】录的时候 $3 没有打开（数据留在 void 里）。重新放视频，再运行同一条命令"; exit 1
  fi
}
say() {
  echo; echo "======== 第 $((N + 1)) 步，共 5 步。现在请你做 ========"
  case $N in
  0) echo "打开哔哩哔哩，放任意一个 2 分钟以上的普通横屏视频，记住标题，进度条拖回开头，不要全屏，确认在播放。";;
  1) echo "打开哔哩哔哩，放刚才那个视频，进度条拖回开头，不要全屏，确认在播放。";;
  2) echo "打开小红书，点开一个 2 分钟以上的竖屏视频（右下角能看到时长；记住作者和标题开头），从头播放。";;
  3) echo "打开小红书，回到刚才那个视频，从头播放。";;
  4) echo "现在还是第 4 步的设置（动画每秒 60 次），没有还原。从屏幕最底边往上滑回到 iOS 桌面，左右翻页几次，打开“设置”上下滑几下，再回桌面。写下看到的：有没有变钝、一顿一顿。做完再运行，它会还原设置并打包。";;
  esac
  echo "做完运行：su -mm -c 'sh $HERE/video_who.sh'（超时设 8 分钟）"
}
# 每个软件一行：这一组里一共交了多少次、平均每秒多少次
who() {
  sed -n 's/.*compositor: \(.*\) (pid \([0-9]*\)) sent \([0-9]*\) in \([0-9.]*\) s to \([^ ]*\) (.*/\2 \3 \4 \5 \1/p' $1 |
    awk '{ k = $5 "（" $1 "）→ " $4; c[k] += $2; s[k] += $3; n[k]++ } END { for (k in c) if (s[k] > 0) printf "%s：%d 次，平均每秒 %.0f 次（%d 段）\n", k, c[k], c[k] / s[k], n[k] }'
}
finish() {
  cp $F/gpu-host.log $F/session.log $D/ 2>/dev/null
  am force-stop $P </dev/null >/dev/null 2>&1; sleep 12
  all_off; for s in $(cat $D/was 2>/dev/null); do switch_on "$s"; done
  { cat $D/version.txt 2>/dev/null; echo "测试前就开着的开关：$(cat $D/was 2>/dev/null | tr '\n' ' ')"
    for g in H1 H0 W1 W2; do [ -s $D/$g.sum ] && echo "$g $(cat $D/$g.sum)" || echo "$g 没测"; done
    for g in H1 H0 W1 W2; do [ -s $D/$g.sum ] || continue
      echo "== $g 画了几帧"
      sed -n 's/.*the display: \([0-9]*\) frames to the app in \([0-9.]*\) s.*/\1 \2/p' $D/$g.gpu |
        awk '{ f += $1; s += $2; r = $2 > 0 ? $1 / $2 : 0; if (NR == 1 || r < a) a = r; if (r > b) b = r } END { if (s) printf "%d 帧，%.1f 秒，平均每秒 %.0f，最低 %.0f，最高 %.0f\n", f, s, f / s, a, b; else print "没有记录" }'
      echo "== $g 谁在交画面（没列出的软件是每 5 秒不到 100 次，不等于没有）"
      who $D/$g.kernel; grep -ahoE '[0-9]+ elsewhere, [0-9]+ not counted' $D/$g.kernel | sort | uniq -c
      echo "== $g 解码会话"; sort $D/$g.sessions | uniq -c | sort -rn | head -n 20
    done
    echo "== 没测的"; cat $D/skipped 2>/dev/null; } > $D/check.txt; cat $D/check.txt
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1; rm -f "${D:?}/ready" "$OUT"
  tar -czf $OUT -C $T --exclude='*.png' --exclude='*.plist' v2.1.5 2>/dev/null && [ -s $OUT ] ||
    { echo "【停】设置已还原，但打包失败（看看手机空间）。再运行一次 sh video_who.sh end"; exit 1; }
  echo 9 > $D/step; echo "打包好了（不含截图）：$OUT"
  echo "======== 全部完成 ======== iDroid 已按测试前的设置重新打开"
}
go_on() {
  N=$((N + 1)); rm -f "${D:?}/ready"; echo $N > $D/step
  if [ $N = 4 ]; then : > $D/ready; say; else prepare; fi
}
[ "$N" = 9 ] && { echo "已经全部完成，结果在 $OUT。想再测一轮用 new"; exit 0; }
if [ ! -e $D/was ]; then # 第一次：什么都还没动，先记下原来的样子
  [ "$1" = end ] && { echo "还没开始，不用还原"; exit 0; }
  grep -qE -e '--(avc|hevc)-decoder|--half-refreshes|--fixed-refresh|--images-in-place|--refresh' $F/ikernel.args 2>/dev/null &&
    { echo "【停】$F/ikernel.args 里有会影响这次测试的参数，原样发回，不要自己删"; exit 1; }
  echo "安装的版本 $(dumpsys package $P | grep -m1 versionName | cut -d= -f2)（$(dumpsys package $P | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2)）" > $D/version.txt
  for a in $F/root/private/var/containers/Bundle/Application/*/*.app; do
    case ${a##*/} in discover.app|bili*.app) cp "$a/Info.plist" $D/${a##*/}.plist;; esac
  done 2>/dev/null
  for s in video.on refresh.half video.copy; do [ -e $F/$s ] && echo $s; done > $D/was.new; mv $D/was.new $D/was
fi
case $1 in
  end) finish; exit 0;;
  redo) [ "$N" -ge 1 ] || { echo "没有可以重做的"; exit 1; }
    N=$((N - 1)); echo $N > $D/step; echo "重做第 $((N + 1)) 步"; prepare; exit 0;;
  skip) [ -n "$2" ] || { echo '用法：sh video_who.sh skip "原因"'; exit 1; }
    echo "第 $((N + 1)) 步没测：$2" >> $D/skipped; [ $N = 4 ] && { finish; exit 0; }; go_on; exit 0;;
  ''|new) ;;
  *) echo "不认识 $1"; exit 1;;
esac
[ -e $D/ready ] || { [ $N = 4 ] && : > $D/ready && say || prepare; exit 0; }
case $N in
  0) rec H1 30 bili;;
  1) rec H0 30 bili;;
  2) rec W1 60 discover;;
  3) rec W2 60 discover;;
  4) finish; exit 0;;
esac
echo "截图：$D/$(name).png，看视频画面正不正常"
go_on
