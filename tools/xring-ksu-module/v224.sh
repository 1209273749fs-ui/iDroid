#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.2.4：拉控制中心、通知中心还断不断档；手机转过来 iOS 跟不跟着转（root）。
#   sh v224.sh        开始；已经在跑就看进度；断线后再运行同一条就行
#   sh v224.sh turn 名字   全部完成以后用：在眼前这个软件里自动换四个方向、各截一张图
#   sh v224.sh end    中途不想做了：还原成测试前的设置、打包
# 全程自动，约 20 分钟，手机放着别动、别转、别碰。最后一项转屏要用户动手，脚本完成后按任务单做。
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; T=/data/local/tmp; D=$T/v2.2.4; OUT=/sdcard/Download/v2.2.4_result.tar.gz
NO=/data/adb/idroid-no-catch-up
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/v224.sh'"; exit 1; }
[ -s sample_clocks.sh ] || { echo "【停】sample_clocks.sh 没有一起推过来"; exit 1; }
mkdir -p $D
say() { echo "$(date +%H:%M:%S) $*" >> $D/progress; }
quiet() { "$@" </dev/null >/dev/null 2>&1; }
args_back() { if [ -s $D/args.was ]; then cat $D/args.was > $F/ikernel.args; elif [ -e $D/args.mine ]; then rm -f "${F:?}/ikernel.args"; fi; rm -f "${D:?}/args.mine"; }
turn_back() {
  [ -s $D/turn.was ] || return
  read -r a u < $D/turn.was; [ "$u" = null ] && u=0
  quiet settings put system user_rotation "$u"; quiet settings put system accelerometer_rotation "${a:-1}"
}
restore() { args_back; turn_back; if [ -e $D/no.was ]; then : > $NO; else rm -f "$NO"; fi; }
fail() { say "【停】$*"; finish; exit 1; }
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || fail "iDroid 不在屏幕最前面"; }
size() { set -- $(dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' '); W=${1:-0}; H=${2:-0}; [ $W -gt 0 ] && [ $H -gt 0 ] || fail "读不到屏幕大小"; }
# 按给的参数重新打开 iDroid，等后台忙完
boot() {
  say "重新打开 iDroid（$*），约 2 分半"
  quiet am force-stop $P; sleep 12; : > $D/args.mine
  { cat $D/args.was 2>/dev/null; echo; for x in "$@"; do echo "$x"; done; } > $F/ikernel.args
  chown "$(stat -c %u:%g $F)" $F/ikernel.args; chmod 600 $F/ikernel.args; chcon --reference=$F $F/ikernel.args 2>/dev/null
  l=$(wc -l < $F/session.log 2>/dev/null || echo 0); quiet am start -n $P/.MainActivity
  n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
  [ $n -lt 150 ] || fail "2 分半了 iOS 桌面还没出来"
  sleep 75; front; size; home
}
home() { quiet input swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H * 50 / 100)) 180; sleep 2; }
# 控制中心 6 次、通知中心 6 次。$1 编号
pulls() {
  front; size; w=$(dumpsys battery 2>/dev/null | awk '$1 == "temperature:" { print $2; exit }'); [ "${w:-0}" -lt 420 ] || fail "电池 $((w / 10)) 度，太热"
  say "$1：拉控制中心、通知中心各 6 次（电池 $w）"
  k=$(wc -l < $F/ikernel.log); g=$(wc -l < $F/gpu-host.log)
  sh sample_clocks.sh $D/$1.clocks 62 & c=$!
  for s in 90 30; do
    j=1; while [ $j -le 6 ]; do
      quiet input swipe $((W * s / 100)) 2 $((W * s / 100)) $((H * 65 / 100)) 450
      [ $j = 1 ] && { sleep 1; screencap -p $D/$1.$s.png; }; sleep 1.6
      quiet input swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H * 50 / 100)) 180; sleep 1.6; j=$((j + 1))
    done
    [ $s = 90 ] && { wc -l < $F/ikernel.log > $D/$1.mid; cut -d' ' -f1 /proc/uptime > $D/$1.midtime; }
  done
  wait $c; front
  sed -n "$((k + 1)),$(cat $D/$1.mid)p" $F/ikernel.log | grep -a 'frames: \|pictures come late\|touch: ' > $D/$1.cc.log
  tail -n +$(($(cat $D/$1.mid) + 1)) $F/ikernel.log | grep -a 'frames: \|pictures come late\|touch: ' > $D/$1.nc.log
  tail -n +$((g + 1)) $F/gpu-host.log | grep -aE 'gpu work|the display:' > $D/$1.gpu
}
# 转屏：不用真的转手机，让安卓换方向，看 iOS 跟不跟。$1 编号
turns() {
  say "$1：自动换四个方向"
  k=$(wc -l < $F/ikernel.log); since=$(date '+%m-%d %H:%M:%S.000')
  quiet settings put system accelerometer_rotation 0
  for r in 0 1 2 3; do quiet settings put system user_rotation $r; sleep 4; size; echo "$1 方向 $r 窗口 ${W}x$H" >> $D/turns.txt; screencap -p $D/$1.turn$r.png; done
  turn_back; sleep 4
  tail -n +$((k + 1)) $F/ikernel.log | grep -a 'device is held as\|motion sensor' >> $D/$1.turns.log
  logcat -d -s iDroid:I -T "$since" 2>/dev/null | grep 'held as' >> $D/$1.turns.log
}
# 每张画面：和上一张隔多久 + 交给屏幕后多久才亮
sums() {
  for x in A1 B1 A2 B2 C1 C2; do for s in cc nc; do [ -s $D/$x.$s.log ] || { echo "$x $s 没测"; continue; }
    sed -n 's/.*); //p; ' $D/$x.$s.log | tr -d '<' | tr ' ' '\n' | awk -F+ -v n="$x $s" 'NF == 2 { c++; t += $2; if ($2 > 17) l++; if ($2 > m) m = $2; if ($1 > 25 && $1 < 300) g++ } END { if (c) printf "%s：%d 张，亮得晚（超过 17 毫秒）%d 张，平均 %.1f 毫秒，最晚 %d；和上一张隔 25～300 毫秒 %d 次\n", n, c, l, t / c, m, g }'
  done
  awk -v n="$x" 'NR > 1 { c++; t += $2; if ($2 >= 1400) f++ } END { if (c) printf "%s：显卡平均 %d MHz，全速占 %d%%\n", n, t / c, f * 100 / c }' $D/$x.clocks; done
}
finish() {
  say "还原设置、打包"; cp $F/gpu-host.log $F/session.log $F/ikernel.log $D/ 2>/dev/null
  cp /data/local/tmp/idroid-boost.log $D/boostd.log 2>/dev/null
  restore; quiet am force-stop $P; sleep 12; quiet am start -n $P/.MainActivity
  { cat $D/version.txt; sums 2>/dev/null; echo "== 转屏"; cat $D/turns.txt $D/*.turns.log 2>/dev/null; } > $D/check.txt
  rm -f "${OUT:?}"; tar -czf $OUT -C $T --exclude='*.png' v2.2.4 2>/dev/null && [ -s $OUT ] && echo "打包好了（不含截图）：$OUT" >> $D/check.txt
  echo 1 > $D/done; say "======== 全部完成 ======== 看 $D/check.txt"
}
worker() {
  trap 'fail "被中断"' TERM INT HUP
  boot --log frames --swaps-pending 3
  for i in 1 2; do : > $NO; sleep 1; pulls A$i; rm -f "$NO"; sleep 1; pulls B$i; done
  boot --log frames; pulls C1; pulls C2; turns home
  finish
}
live() { [ -s $D/pid ] && grep -qa v224.sh /proc/$(cat $D/pid)/cmdline 2>/dev/null; }
case $1 in
  turn) [ -e $D/done ] || { echo "先跑完再用"; exit 1; }
    case $2 in ''|*[!a-z0-9]*) echo "名字只用小写字母和数字，比如 notes"; exit 1;; esac
    fail() { echo "【停】$*"; turn_back; exit 1; }
    trap 'turn_back; exit 1' TERM INT HUP
    echo "$(settings get system accelerometer_rotation </dev/null) $(settings get system user_rotation </dev/null)" > $D/turn.was
    front; turns "$2"; grep "^$2 " $D/turns.txt | tail -n 4; cat "$D/$2.turns.log"; exit 0;;
  work) echo $$ > $D/pid; worker; exit 0;;
  end) live && { kill "$(cat $D/pid)"; echo "正在停，约 2 分钟后再运行一次不带 end 的看结果"; exit 0; }
    [ -e $D/was ] && [ ! -e $D/done ] && finish; tail -n 2 $D/progress; exit 0;;
esac
if [ -e $D/done ]; then cat $D/check.txt; tail -n 3 $D/progress; exit 0; fi
if live; then tail -n 5 $D/progress; echo "还在跑，过几分钟再运行同一条"; exit 0; fi
[ -e $D/was ] && { finish; echo "【停】上次中途断了，已还原。先看 check.txt；要重来就把 $D 改名再运行"; exit 1; }
pidof libgpuhost.so > /dev/null || { echo "【停】先打开 iDroid、展开手机、停在 iOS 桌面"; exit 1; }
grep -qE -e '--log|--swaps-pending|--refresh|--held-upright' $F/ikernel.args 2>/dev/null && { echo "【停】$F/ikernel.args 里已有会影响测试的参数，原样发回，不要自己删"; exit 1; }
grep -q 'idroid-boostd v1.27 启动成功' /data/local/tmp/idroid-boost.log 2>/dev/null || { echo "【停】没看到 v1.27 模块启动的记录。请用户先装好 v1.27 模块"; exit 1; }
[ -e $F/ikernel.args ] && cp $F/ikernel.args $D/args.was; [ -e $NO ] && : > $D/no.was
echo "$(settings get system accelerometer_rotation </dev/null) $(settings get system user_rotation </dev/null)" > $D/turn.was
echo "安装的版本 $(dumpsys package $P | grep -m1 versionName | cut -d= -f2)" > $D/version.txt; : > $D/was
setsid nohup sh "$HERE/v224.sh" work > $D/worker.txt 2>&1 < /dev/null &
echo "开始了，约 20 分钟，不要碰手机。每隔几分钟运行同一条命令看进度。"
