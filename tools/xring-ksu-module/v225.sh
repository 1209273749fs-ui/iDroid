#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.2.5：转屏修好没有；控制中心有多少是玻璃效果；游戏、视频的画面肯不肯单独交给显示（root）。
#   sh v225.sh open 普通|4层|4层转   用这种参数重新打开 iDroid，约 1 分半，打完“好了”才能往下做
#   sh v225.sh pull 名字             自动拉 6 次控制中心（内屏、桌面），约 30 秒
#   sh v225.sh turn 名字             在眼前的软件里自动换四个方向、各截一张图，约 20 秒
#   sh v225.sh hold 名字             用户手里拿着手机时，记下方向、锁、加速度，截一张图，约 3 秒
#   sh v225.sh see 名字              录眼前的游戏或视频 30 秒
#   sh v225.sh end                   还原参数、打包、出结果
# 名字只用小写字母和数字。每条都是跑完才返回，断线了重新运行那一条就行（同名会覆盖）。
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; T=/data/local/tmp; D=$T/v2.2.5; OUT=/sdcard/Download/v2.2.5_result.tar.gz
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/v225.sh …'"; exit 1; }
mkdir -p $D
quiet() { "$@" </dev/null >/dev/null 2>&1; }
stop() { echo "【停】$*"; exit 1; }
args_back() {
  [ -e $D/args.mine ] || return
  if [ -s $D/args.was ]; then cat $D/args.was > $F/ikernel.args; else rm -f "${F:?}/ikernel.args"; fi
  rm -f "${D:?}/args.mine"
}
turn_back() {
  [ -s $D/turn.was ] || return
  read -r a u < $D/turn.was; [ "$u" = null ] && u=0
  quiet settings put system user_rotation "$u"; quiet settings put system accelerometer_rotation "${a:-1}"
  rm -f "${D:?}/turn.was"
}
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || stop "iDroid 不在屏幕最前面"; }
size() { set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' '); W=${1:-0}; H=${2:-0}; [ $W -gt 0 ] && [ $H -gt 0 ] || stop "读不到屏幕大小"; }
name() { case $1 in ''|*[!a-z0-9]*) stop "名字只用小写字母和数字，比如 notes";; esac; }
lines() { wc -l < "$1" 2>/dev/null || echo 0; }
# 重新打开会盖掉上一次的日志：先另存。
keep() { cp $F/ikernel.log $D/ikernel.$(cat $D/mode 2>/dev/null || echo first).log 2>/dev/null; cp $F/gpu-host.log $D/gpu-host.$(cat $D/mode 2>/dev/null || echo first).log 2>/dev/null; }
power() { awk -v i="$(cat /sys/class/power_supply/battery/current_now 2>/dev/null)" -v v="$(cat /sys/class/power_supply/battery/voltage_now 2>/dev/null)" 'BEGIN { if (i < 0) i = -i; if (i > 0 && i < 20000) i *= 1000; printf "%.1f\n", i * v / 1e12 }'; }
warm() { dumpsys battery 2>/dev/null | awk '$1 == "temperature:" { print $2; exit }'; }
frames() { # 文件 标题：张数，以及和上一张隔 25～300 毫秒的次数
  sed -n 's/.*frames: .*); *//p; s/.*frames: .*longest [0-9]*);//p' "$1" | tr -d '<' | tr ' ' '\n' | awk -F+ -v n="$2" 'NF == 2 { c++; t += $2; if ($2 > 17) l++; if ($2 > m) m = $2; if ($1 > 25 && $1 < 300) g++ } END { if (c) printf "%s：%d 张，亮得晚（超过 17 毫秒）%d 张，平均 %.1f 毫秒，最晚 %d；和上一张隔 25～300 毫秒 %d 次\n", n, c, l, t / c, m, g; else print n "：没录到画面" }'
}
case $1 in
  open)
    case $2 in 普通) m=plain; set -- --log frames --home-log;; 4层) m=four; set -- --log frames --planes 4;; 4层转) m=turned; set -- --log frames --planes 4r;; *) stop "open 后面写 普通、4层 或 4层转";; esac
    [ -d $F ] || stop "没找到 iDroid 的数据"
    if [ ! -e $D/args.mine ]; then
      grep -qE -e '--log|--planes|--home-log' $F/ikernel.args 2>/dev/null && stop "$F/ikernel.args 里已有会影响测试的参数，原样发回，不要自己删"
      rm -f "${D:?}/args.was"; [ -e $F/ikernel.args ] && cp $F/ikernel.args $D/args.was; : > $D/args.mine
    fi
    keep; echo $m > $D/mode; quiet am force-stop $P; sleep 10
    { cat $D/args.was 2>/dev/null; echo; for x in "$@"; do echo "$x"; done; } > $F/ikernel.args
    chown "$(stat -c %u:%g $F)" $F/ikernel.args; chmod 600 $F/ikernel.args; chcon --reference=$F $F/ikernel.args 2>/dev/null
    l=$(lines $F/session.log); quiet am start -n $P/.MainActivity
    n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
    [ $n -lt 150 ] || stop "2 分半了 iOS 桌面还没出来"
    sleep 45; front; echo "好了：$m（$n 秒出桌面）" | tee -a $D/opened.txt;;
  pull) name "$2"; front; size; [ $W -ge 1500 ] && [ $H -ge 1500 ] || stop "要展开手机"
    k=$(lines $F/ikernel.log); g=$(lines $F/gpu-host.log); [ -s sample_clocks.sh ] && { sh sample_clocks.sh $D/$2.clocks 26 & c=$!; }
    j=1; while [ $j -le 6 ]; do
      quiet input swipe $((W * 95 / 100)) 2 $((W * 95 / 100)) $((H * 65 / 100)) 450
      [ $j = 1 ] && { sleep 1; screencap -p $D/$2.png; }; sleep 1.5
      quiet input swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H * 50 / 100)) 180; sleep 1.5; j=$((j + 1))
    done
    sleep 1; [ -n "$c" ] && wait $c
    tail -n +$((k + 1)) $F/ikernel.log | grep -aE 'frames: |come late' > $D/$2.frames; tail -n +$((g + 1)) $F/gpu-host.log | grep -aE 'gpu work|the display:' > $D/$2.gpu
    { frames $D/$2.frames "$2"; awk -v n="$2" 'NR > 1 { c++; t += $2; if ($2 >= 1400) f++ } END { if (c) printf "%s：显卡平均 %d MHz，全速占 %d%%\n", n, t / c, f * 100 / c }' $D/$2.clocks 2>/dev/null; } | tee -a $D/pulls.txt;;
  turn) name "$2"; front; trap 'turn_back; exit 1' TERM INT HUP
    echo "$(settings get system accelerometer_rotation </dev/null) $(settings get system user_rotation </dev/null)" > $D/turn.was
    quiet settings put system accelerometer_rotation 0
    for r in 0 1 2 3; do quiet settings put system user_rotation $r; sleep 4; size; echo "$2 方向 $r 窗口 ${W}x$H" | tee -a $D/turns.txt; screencap -p $D/$2.turn$r.png; done
    turn_back;;
  hold) name "$2"; front; size
    { echo "== $2 $(date +%H:%M:%S) 窗口 ${W}x$H"
      echo "自动旋转（当前 内屏 外屏）：$(settings get system accelerometer_rotation </dev/null) $(settings get system accelerometer_rotation_inner </dev/null) $(settings get system accelerometer_rotation_outer </dev/null)"
      echo "iOS 外屏的旋转锁（1 是锁着）：$(cat $F/orientation-lock 2>/dev/null || echo 没有这个文件)"
      dumpsys window displays 2>/dev/null | grep -m1 -o 'mCurrentRotation=[A-Z_0-9]*'
      dumpsys sensorservice 2>/dev/null | grep -A 12 -iE 'accelerometer.*: last' | tail -n 1
      grep -a 'is held as' $F/ikernel.log | tail -n 1
      grep -aiE 'surface orientation|orientation lock' $F/ikernel.log | tail -n 4
      logcat -d -s iDroid:I 2>/dev/null | grep -E 'outer orientation lock|orientation window' | tail -n 3; } | tee -a $D/holds.txt
    screencap -p $D/$2.hold.png;;
  see) name "$2"; front; k=$(lines $F/ikernel.log); g=$(lines $F/gpu-host.log); screencap -p $D/$2.png
    b=$(warm); : > $D/$2.power; n=0; while [ $n -lt 30 ]; do power >> $D/$2.power; sleep 1; n=$((n + 1)); done; sleep 11; front
    tail -n +$((k + 1)) $F/ikernel.log | grep -aE 'planes: |frames: ' > $D/$2.planes; tail -n +$((g + 1)) $F/gpu-host.log | grep -aE 'gpu work|the display:' > $D/$2.gpu
    { echo "== $2（$(cat $D/mode 2>/dev/null)）电池 $b → $(warm)，平均 $(awk '{ t += $1 } END { printf "%.1f", t / NR }' $D/$2.power) W"; grep -aE 's of swaps|handing a picture' $D/$2.planes | sed 's/.*planes: //'; } | tee -a $D/seen.txt;;
  end) turn_back; keep; w=; [ -e $D/args.mine ] && w=1; args_back
    cp $F/session.log $D/ 2>/dev/null; cp $T/idroid-boost.log $D/boostd.log 2>/dev/null
    [ -n "$w" ] && { quiet am force-stop $P; sleep 10; quiet am start -n $P/.MainActivity; }
    cat $D/opened.txt $D/pulls.txt $D/turns.txt $D/holds.txt $D/seen.txt 2>/dev/null > $D/check.txt
    rm -f "${OUT:?}"; tar -czf $OUT -C $T --exclude='*.png' v2.2.5 2>/dev/null; cat $D/check.txt
    [ -s $OUT ] && echo "已还原。打包好了（不含截图）：$OUT" || echo "【注意】已还原，但没打包成功";;
  *) sed -n 4,11p "$HERE/v225.sh";;
esac
