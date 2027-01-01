#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.2.3：自动帧率省不省电、滑动顺不顺；图片只搬一次有没有用、会不会显示旧内容（root）。
#   sh v220.sh            做下一步；做完它说的事，再运行同一条，直到“全部完成”
#   sh v220.sh skip "原因"  这一步实在做不了
#   sh v220.sh redo       上一步不算，重新准备、重录
#   sh v220.sh end        中途不想做了：还原成测试前的设置、打包
#   sh v220.sh new        全部完成以后想再测一轮：旧结果改名留着，从头开始
# 断线、超时、中途停下都不要紧：再运行同一条，它会接着做这一步。
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; T=/data/local/tmp; D=$T/v2.2.3; OUT=/sdcard/Download/v2.2.3_result.tar.gz
SW="refresh.fixed refresh.half images.inplace video.on video.copy"; STEPS=10
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/v220.sh'"; exit 1; }
[ -s heat_test.sh ] || { echo "【停】heat_test.sh 没有一起推过来"; exit 1; }
if [ "$1" = new ]; then
  [ "$(cat $D/step 2>/dev/null)" = 99 ] || { echo "上一轮还没完成。继续就不要加 new；不想做了用 end"; exit 1; }
  mv $D $D.$(date +%m%d%H%M%S) || exit 1
fi
mkdir -p $D; N=$(cat $D/step 2>/dev/null || echo 0)
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || { echo "【停】iDroid 不在屏幕最前面，先回到 iOS 再运行"; exit 1; }; }
# 这一步属于哪一组设置：A 旧做法，B 只开自动帧率，C 两样都开（平时的样子），T 和 C 一样但多记日志
group() { case $1 in 0|1) echo A;; 2|3) echo B;; 4|5|6|7) echo C;; 8|9) echo T;; esac; }
all_off() { for s in $SW; do rm -f "${F:?}/$s"; done; }
switch_on() { : > "${F:?}/${1:?}"; chmod 644 "${F:?}/${1:?}"; }
args_back() { if [ -s $D/args.was ]; then cat $D/args.was > $F/ikernel.args; elif [ -e $D/args.mine ]; then rm -f "${F:?}/ikernel.args"; fi; rm -f "${D:?}/args.mine"; }
settings() {
  all_off; args_back
  case $1 in
    A) switch_on refresh.fixed; switch_on images.inplace;;
    B) switch_on images.inplace;;
    T) : > $D/args.mine; { cat $D/args.was 2>/dev/null; echo; echo --log; echo frames; } > $F/ikernel.args
       chown "$(stat -c %u:%g $F)" $F/ikernel.args; chmod 600 $F/ikernel.args; chcon --reference=$F $F/ikernel.args 2>/dev/null;;
  esac
}
need() { grep -qa "$1" $F/ikernel.log || { echo "【停】日志里没有这一组该有的一行：$1。把 $F/ikernel.log 里带 display、beats、image 的行原样发回，然后运行 end"; exit 1; }; }
none() { ! grep -qa "$1" $F/ikernel.log || { echo "【停】日志里有这一组不该有的一行：$1。原样发回，然后运行 end"; exit 1; }; }
# 强行停止，按这一组的设置重新打开，等后台忙完，再核对设置真的生效了
prepare() {
  g=$(group $N); rm -f "${D:?}/ready"
  am force-stop $P </dev/null >/dev/null 2>&1; sleep 12
  settings $g
  l=$(wc -l < $F/session.log 2>/dev/null || echo 0)
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1; echo "正在按 $g 组的设置重新打开 iDroid，约 2 分半，不要打断……"
  n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
  [ $n -lt 150 ] || { echo "【停】2 分半了 iOS 桌面还没出来。写下屏幕上看到的，再运行同一条命令；第二次还这样就运行 end"; exit 1; }
  sleep 90
  if [ $g = A ]; then need 'display counts in whole refreshes'; none 'display follows'
  else need 'display follows what is drawn'; need 'no frame is asked to last three beats'; none 'after all'; fi
  case $g in A|B) none 'copies an image once';; *) need 'copies an image once';; esac
  grep -a 'ikernel: .*\(display\|beats\|image once\)' $F/ikernel.log | head -n 12 > $D/$g.settings
  echo $g > $D/ready; say
}
cool_enough() {
  w=$(dumpsys battery 2>/dev/null | awk '$1 == "temperature:" { print $2; exit }')
  case $w in ''|*[!0-9]*) echo "【停】读不到电池温度，不录。原样写下，再试一次"; exit 1;; esac
  most=420; [ -e $D/hot ] && most=370
  [ $w -lt $most ] || { : > $D/hot; echo "【停】电池 $((w / 10)) 度，放凉到 37 度以下再运行同一条命令（先把视频暂停）"; exit 1; }
  rm -f "${D:?}/hot"
}
# $1 heat_test 的方式 $2 编号 $3 秒数 $4 应该开着的软件（进程名，空着不查）
rec() {
  front; cool_enough; rm -f "${D:?}/${2:?}".*
  screencap -p $D/$2.before.png
  PERF=6; export PERF; sh heat_test.sh "$1" $D "$2" "$3" || exit 1
  front; screencap -p $D/$2.png
  [ -z "$4" ] || awk -v p="$4" '$1 == 1 && $2 >= 3 && index($4, p) { ok = 1 } END { exit !ok }' $D/$2.cpu ||
    echo "【注意】$4 几乎没用处理器。看截图：视频真的在播就算数，写明这一条；没在播就运行 redo"
}
say() {
  echo; echo "======== 第 $((N + 1)) 步，共 $STEPS 步。现在请你做 ========"
  case $N in
  0) echo "打开小红书，点开一个 5 分钟以上的竖屏视频（右下角能看到时长；记住作者和标题开头，后面还要用），从头播放。";;
  2|4) echo "打开小红书，回到第 1 步那个视频，从头播放。";;
  1|3|5) echo "上滑回 iOS 桌面，打开“设置”，停在第一页最上面，手离开屏幕。脚本会自己上下滑。";;
  6) echo "看图片会不会停在旧内容。逐项做、逐项写“正常”或看到的样子："
     echo "  a 桌面上的时钟、天气小组件；  b 控制中心的亮度条、音量条拖一下；  c 照片：翻几张，打开一张点编辑、裁剪一下再取消；"
     echo "  d 备忘录：新建一条，打 abc 再删掉，看光标，最后删掉这条；  e 地图：放大、缩小、拖动；  f 小红书里的动图或表情。"
     echo "有旧画面、花块、图标不对就截图并写明是哪一项。";;
  7) echo "【摘掉散热背夹】。打开小红书，回到第 1 步那个视频，从头播放。要录 5 分钟，不要碰屏幕。";;
  8) echo "（背夹可以戴回去）打开“设置”，停在第一页最上面，手离开屏幕。脚本会自己滑。";;
  9) echo "把控制中心从右上角拉下来、收起来，做 3 次，每次隔 3 秒。再从桌面打开“设置”、回桌面，做 3 次。能自己做就自己做，不行请用户做。";;
  esac
  echo "做完运行：su -mm -c 'sh $HERE/v220.sh'（超时设 10 分钟）"
}
# 每次滑完停 2.6 秒，让画面真正停住；手指 300 毫秒，好看出第一次移动和第一张画面隔多久
touches() {
  front; set -- $(dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' ')
  [ "${1:-0}" -gt 0 ] && [ "${2:-0}" -gt 0 ] || { echo "【停】读不到屏幕大小"; exit 1; }
  X=$(($1 / 2)); LOW=$(($2 * 70 / 100)); HIGH=$(($2 * 40 / 100)); wc -l < $F/ikernel.log > $D/T.from
  echo "自动滑 16 次，约 1 分钟，不要碰屏幕"
  for i in 1 2 3 4 5 6 7 8; do
    input swipe $X $LOW $X $HIGH 300 </dev/null >/dev/null 2>&1; sleep 2.6
    input swipe $X $HIGH $X $LOW 300 </dev/null >/dev/null 2>&1; sleep 2.6
  done
  lines T1; [ "$(grep -c 'touch:' $D/T1.log)" -ge 8 ] || echo "【注意】触摸记录只有 $(grep -c 'touch:' $D/T1.log) 条，写进结果"
}
lines() { tail -n +$(($(cat $D/T.from) + 1)) $F/ikernel.log | grep -aE 'touch: |frames: |swap rhythm' > $D/$1.log; wc -l < $F/ikernel.log > $D/T.from; }
# 每个软件一行：这一组里一共交了多少次、平均每秒多少次
who() {
  sed -n 's/.*compositor: \(.*\) (pid \([0-9]*\)) sent \([0-9]*\) in \([0-9.]*\) s to \([^ ]*\) (.*/\2 \3 \4 \5 \1/p' $1 |
    awk '{ k = $5 "（" $1 "）→ " $4; c[k] += $2; s[k] += $3; n[k]++ } END { for (k in c) if (s[k] > 0) printf "%s：%d 次，平均每秒 %.0f 次（%d 段）\n", k, c[k], c[k] / s[k], n[k] }'
}
report() {
  cat $D/version.txt; echo "测试前就开着的开关：$(cat $D/was 2>/dev/null | tr '\n' ' ')"
  for g in A1 B1 C1 A2 B2 C2 L; do [ -s $D/$g.sum ] && echo "$g $(cat $D/$g.sum)" || echo "$g 没测"; done
  for g in A1 B1 C1 A2 B2 C2 L; do [ -s $D/$g.sum ] || continue
    echo "== $g 画了几帧"
    sed -n 's/.*the display: \([0-9]*\) frames to the app in \([0-9.]*\) s.*/\1 \2/p' $D/$g.gpu |
      awk '{ f += $1; s += $2; r = $2 > 0 ? $1 / $2 : 0; if (NR == 1 || r < a) a = r; if (r > b) b = r } END { if (s) printf "%d 帧，%.1f 秒，平均每秒 %.0f，最低 %.0f，最高 %.0f\n", f, s, f / s, a, b; else print "没有记录" }'
    echo "== $g 最忙的进程"; awk '$1 == 1 && ++n <= 6' $D/$g.cpu
    echo "== $g 谁在交画面"; who $D/$g.kernel
  done
  echo "== 触摸"; grep -ah 'touch:' $D/T1.log 2>/dev/null | sed 's/^.*touch:/touch:/'
  for g in A B C T; do echo "== $g 组的设置"; cat $D/$g.settings 2>/dev/null; done
  echo "== 没测的"; cat $D/skipped 2>/dev/null
}
finish() {
  cp $F/gpu-host.log $F/session.log $F/ikernel.log $D/ 2>/dev/null
  am force-stop $P </dev/null >/dev/null 2>&1; sleep 12
  all_off; args_back; for s in $(cat $D/was 2>/dev/null); do switch_on "$s"; done
  report > $D/check.txt; cat $D/check.txt
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1; rm -f "${D:?}/ready" "$OUT"
  tar -czf $OUT -C $T --exclude='*.png' v2.2.3 2>/dev/null && [ -s $OUT ] ||
    { echo "【停】设置已还原，但打包失败（看看手机空间）。再运行一次 sh v220.sh end"; exit 1; }
  echo 99 > $D/step; echo "打包好了（不含截图）：$OUT"
  echo "======== 全部完成 ======== iDroid 已按测试前的设置重新打开"
}
# 同一组的下一步不用重开 iDroid
go_on() {
  N=$((N + 1)); echo $N > $D/step
  [ $N = $STEPS ] && { finish; exit 0; }
  if [ "$(cat $D/ready 2>/dev/null)" = "$(group $N)" ]; then say; else prepare; fi
}
[ "$N" = 99 ] && { echo "已经全部完成，结果在 $OUT。想再测一轮用 new"; exit 0; }
if [ ! -e $D/was ]; then # 第一次：什么都还没动，先记下原来的样子
  [ "$1" = end ] && { echo "还没开始，不用还原"; exit 0; }
  grep -qE -e '--(avc|hevc)-decoder|--half-refreshes|--fixed-refresh|--images-in-place|--refresh|--log' $F/ikernel.args 2>/dev/null &&
    { echo "【停】$F/ikernel.args 里有会影响这次测试的参数，原样发回，不要自己删"; exit 1; }
  v=$(dumpsys package $P | grep -m1 versionName | cut -d= -f2)
  echo "安装的版本 $v（$(dumpsys package $P | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2)）" > $D/version.txt
  [ -e $F/ikernel.args ] && cp $F/ikernel.args $D/args.was
  for s in $SW; do [ -e $F/$s ] && echo $s; done > $D/was.new; mv $D/was.new $D/was
fi
case $1 in
  end) finish; exit 0;;
  redo) [ "$N" -ge 1 ] || { echo "没有可以重做的"; exit 1; }
    N=$((N - 1)); echo $N > $D/step; echo "重做第 $((N + 1)) 步"
    if [ "$(cat $D/ready 2>/dev/null)" = "$(group $N)" ]; then say; else prepare; fi; exit 0;;
  skip) [ -n "$2" ] || { echo '用法：sh v220.sh skip "原因"'; exit 1; }
    echo "第 $((N + 1)) 步没测：$2" >> $D/skipped; go_on; exit 0;;
  ''|new) ;;
  *) echo "不认识 $1"; exit 1;;
esac
[ $N = $STEPS ] && { finish; exit 0; }
[ "$(cat $D/ready 2>/dev/null)" = "$(group $N)" ] && pidof libgpuhost.so > /dev/null || { prepare; exit 0; }
case $N in
  0) rec still A1 60 discover;;
  1) rec list A2 25;;
  2) rec still B1 60 discover;;
  3) rec list B2 25;;
  4) rec still C1 60 discover;;
  5) rec list C2 25;;
  6) ;;
  7) rec still L 300 discover;;
  8) touches;;
  9) lines T2;;
esac
go_on
