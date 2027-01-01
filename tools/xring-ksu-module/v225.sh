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
P=dev.idroid.panel; F=/data/data/$P/files/duo; T=/data/local/tmp; OUT=/sdcard/Download/v2.2.5_result.tar.gz
K=$T/v2.2.5.keep   # 要还原的东西和这一轮的目录名，还原成功才删
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/v225.sh …'"; exit 1; }
quiet() { "$@" </dev/null >/dev/null 2>&1; }
stop() { echo "【停】$*"; exit 1; }
mkdir -p $K || stop "建不了 $K"
# 每一轮一个新目录，不和上一轮的混在一起。
[ -s $K/run ] || echo "v2.2.5-$(date +%m%d-%H%M%S)" > $K/run
RUN=$(cat $K/run 2>/dev/null); case $RUN in v2.2.5-*) ;; *) stop "写不了 $K/run（存储满了？）";; esac
D=$T/$RUN; mkdir -p $D || stop "建不了 $D"
# 参数文件：先备份、核对一致，才改；还原、核对一致，才删备份。
args_keep() {
  [ -e $K/args.ok ] && return
  rm -f $K/args.was $K/args.none
  if [ -e $F/ikernel.args ]; then
    cp $F/ikernel.args $K/args.was && cmp -s $F/ikernel.args $K/args.was || stop "备份 ikernel.args 失败，什么都没改"
  else
    : > $K/args.none; [ -e $K/args.none ] || stop "写不了备份，什么都没改"
  fi
  [ -e $F/motion.log ] || : > $K/motion.mine
  sync; : > $K/args.ok; [ -e $K/args.ok ] || stop "写不了备份，什么都没改"
}
args_back() {
  [ -e $K/args.ok ] || return 0
  if [ -e $K/args.none ]; then rm -f $F/ikernel.args; [ ! -e $F/ikernel.args ] || return 1
  else cat $K/args.was > $F/ikernel.args; cmp -s $F/ikernel.args $K/args.was || return 1; fi
  [ -e $K/motion.mine ] && rm -f $F/motion.log
  rm -f $K/args.ok $K/args.was $K/args.none $K/motion.mine
}
# 旋转设置：小米内屏、外屏各有一份。
TURNS="accelerometer_rotation user_rotation accelerometer_rotation_inner accelerometer_rotation_outer user_rotation_inner user_rotation_outer"
turn_keep() {
  : > $K/turn.new
  for x in $TURNS; do echo "$x $(settings get system $x </dev/null 2>/dev/null)" >> $K/turn.new; done
  [ "$(grep -cE '^[a-z_]+ [0-9a-z]+$' $K/turn.new)" = 6 ] && mv $K/turn.new $K/turn.was || stop "读不到旋转设置，什么都没改"
}
turn_back() {
  [ -s $K/turn.was ] || return 0
  bad=; while read -r x y; do [ "$y" = null ] || quiet settings put system $x "$y"; done < $K/turn.was; sleep 1
  while read -r x y; do [ "$y" = null ] || [ "$(settings get system $x </dev/null)" = "$y" ] || bad="$bad $x"; done < $K/turn.was
  [ -z "$bad" ] || { echo "【注意】旋转设置没还原好：$bad"; return 1; }
  rm -f $K/turn.was
}
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || stop "iDroid 不在屏幕最前面"; }
size() { set -- $(dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' '); W=${1:-0}; H=${2:-0}; [ $W -gt 0 ] && [ $H -gt 0 ] || stop "读不到屏幕大小"; }
name() { case $1 in ''|*[!a-z0-9]*) stop "名字只用小写字母和数字，比如 notes";; esac; }
lines() { wc -l < "$1" 2>/dev/null || echo 0; }
# 重新打开会盖掉上一次的日志：先另存。
keep() { cp $F/ikernel.log $D/ikernel.$(cat $D/mode 2>/dev/null || echo first).log 2>/dev/null; cp $F/gpu-host.log $D/gpu-host.$(cat $D/mode 2>/dev/null || echo first).log 2>/dev/null; }
power() { awk -v i="$(cat /sys/class/power_supply/battery/current_now 2>/dev/null)" -v v="$(cat /sys/class/power_supply/battery/voltage_now 2>/dev/null)" 'BEGIN { if (i < 0) i = -i; if (i < 20000) i *= 1000; if (v < 100000) v *= 1000; printf "%.1f\n", i * v / 1e12 }'; }
warm() { cat /sys/class/power_supply/battery/temp 2>/dev/null; }
now() { cut -d' ' -f1 /proc/uptime; }
# 内核每 2 秒数一次，行里写着从几秒到几秒：只加起来完全落在 [A, B] 里的。
sums() { # 文件 A B
  for k in 'swaps: ' 'handing over: '; do
    sed -n "s/.*planes: from \([0-9.]*\) to \([0-9.]*\), $k/\1 \2 /p" "$1" | awk -v a="$2" -v b="$3" -v k="$k" '$1 >= a && $2 <= b { n++; sub(/^[0-9.]+ [0-9.]+ /, ""); m = split($0, p, / \| /); for (i = 1; i <= m; i++) { q = p[i]; x = q; sub(/=[0-9]+$/, "", x); sub(/.*=/, "", q); if (!(x in c)) o[++u] = x; c[x] += q } } END { printf "%s", k; if (!n) printf "没有数据"; for (i = 1; i <= u; i++) printf "%s%s=%d", (i > 1 ? " | " : ""), o[i], c[o[i]]; print "" }'
  done
}
frames() { # 文件 标题：张数，以及和上一张隔 25～300 毫秒的次数
  sed -n 's/.*frames: .*); *//p; s/.*frames: .*longest [0-9]*);//p' "$1" | tr -d '<' | tr ' ' '\n' | awk -F+ -v n="$2" 'NF == 2 { c++; t += $2; if ($2 > 17) l++; if ($2 > m) m = $2; if ($1 > 25 && $1 < 300) g++ } END { if (c) printf "%s：%d 张，亮得晚（超过 17 毫秒）%d 张，平均 %.1f 毫秒，最晚 %d；和上一张隔 25～300 毫秒 %d 次\n", n, c, l, t / c, m, g; else print n "：没录到画面" }'
}
case $1 in
  open)
    case $2 in 普通) m=plain; set -- --log frames --home-log;; 4层) m=four; set -- --log frames --planes 4;; 4层转) m=turned; set -- --log frames --planes 4r;; *) stop "open 后面写 普通、4层 或 4层转";; esac
    [ -d $F ] || stop "没找到 iDroid 的数据"
    [ -e $K/args.ok ] || { grep -qE -e '--log|--planes|--home-log' $F/ikernel.args 2>/dev/null && stop "$F/ikernel.args 里已有会影响测试的参数，原样发回，不要自己删"; }
    args_keep
    keep; echo $m > $D/mode; quiet am force-stop $P; sleep 10
    { cat $K/args.was 2>/dev/null; echo; for x in "$@"; do echo "$x"; done; } > $K/args.new; cat $K/args.new > $F/ikernel.args; cmp -s $K/args.new $F/ikernel.args || stop "参数没写进去（存储满了？），运行 end 还原"
    : > $F/motion.log
    for x in ikernel.args motion.log; do chown "$(stat -c %u:%g $F)" $F/$x; chmod 600 $F/$x; chcon --reference=$F $F/$x 2>/dev/null; done; : > $K/began
    l=$(lines $F/session.log); quiet am start -n $P/.MainActivity
    n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
    [ $n -lt 150 ] || stop "2 分半了 iOS 桌面还没出来"
    n2=0; while [ ! $F/root/private/var/idroid/home-ready -nt $K/began ]; do [ $n2 -lt 60 ] || stop "iOS 桌面一直没准备好"; sleep 1; n2=$((n2 + 1)); done
    case $m in plain) w='--home-log is on';; *) w='says it has 4 layers';; esac
    grep -aqE -e "$w" $F/ikernel.log || stop "参数没生效（日志里没有“$w”），不用往下测"
    grep -aE 'says it has' $F/ikernel.log | tee -a $D/opened.txt
    sleep 40; front; echo "好了：$m（$n 秒出桌面）" | tee -a $D/opened.txt;;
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
  turn) name "$2"; front; turn_back || exit 1; turn_keep; trap turn_back EXIT; trap 'exit 1' TERM INT HUP
    quiet settings put system accelerometer_rotation 0
    for r in 0 1 2 3; do quiet settings put system user_rotation $r; sleep 4; size; echo "$2 方向 $r 窗口 ${W}x$H" | tee -a $D/turns.txt; screencap -p $D/$2.turn$r.png; done;;
  hold) name "$2"; front; size
    { echo "== $2 $(date +%H:%M:%S) 窗口 ${W}x$H"
      echo "自动旋转（当前 内屏 外屏）：$(settings get system accelerometer_rotation </dev/null) $(settings get system accelerometer_rotation_inner </dev/null) $(settings get system accelerometer_rotation_outer </dev/null)"
      echo "iOS 外屏的旋转锁（1 是锁着）：$(cat $F/orientation-lock 2>/dev/null || echo 没有这个文件)"
      dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'mCurrentRotation=[A-Z_0-9]*'
      dumpsys sensorservice 2>/dev/null | grep -A 12 -iE 'accelerometer.*: last' | tail -n 1
      grep -a 'is held as' $F/ikernel.log | tail -n 1
      grep -aiE 'surface orientation|orientation lock' $F/ikernel.log | tail -n 4
      grep -a 'outer-lock' $F/session.log | tail -n 3 | cut -f1,3-
      logcat -d -s iDroid:I 2>/dev/null | grep -E 'motion given' | tail -n 3 | sed 's/.*motion given: /送进 iOS 的：/'; } | tee -a $D/holds.txt
    screencap -p $D/$2.hold.png;;
  see) name "$2"; front; t=$(warm); [ "${t:-0}" -lt 440 ] || stop "电池 $t（44 度以上），放凉再测"
    k=$(lines $F/ikernel.log); g=$(lines $F/gpu-host.log); screencap -p $D/$2.png
    b=$t; A=$(now); : > $D/$2.power; n=0; why=
    while [ $n -lt 30 ]; do power >> $D/$2.power; sleep 1; n=$((n + 1)); t=$(warm); [ "${t:-0}" -lt 440 ] || { why="，到 44 度提前停"; break; }; done
    E=$(now); front; sleep 11
    tail -n +$((k + 1)) $F/ikernel.log | grep -aE 'planes: |frames: ' > $D/$2.planes; tail -n +$((g + 1)) $F/gpu-host.log | grep -aE 'gpu work|the display:' > $D/$2.gpu
    { echo "== $2（$(cat $D/mode 2>/dev/null)）$n 秒$why，电池 $b → $t，平均 $(awk '{ t += $1 } END { printf "%.1f", t / NR }' $D/$2.power) W"
      if [ "$(cat $D/mode 2>/dev/null)" = plain ]; then frames $D/$2.planes "$2"; else sums $D/$2.planes $A $E; fi; } | tee -a $D/seen.txt;;
  end) ok=1; turn_back || ok=; keep; w=; [ -e $K/args.ok ] && w=1; args_back || ok=
    cp $F/session.log $D/ 2>/dev/null; cp $T/idroid-boost.log $D/boostd.log 2>/dev/null
    [ -n "$w" ] && [ -n "$ok" ] && { quiet am force-stop $P; sleep 10; quiet am start -n $P/.MainActivity; }
    for x in opened pulls turns holds seen; do cat $D/$x.txt 2>/dev/null; done > $D/check.txt
    rm -f $OUT; tar -czf $OUT -C $T --exclude='*.png' $RUN 2>/dev/null; cat $D/check.txt
    [ -s $OUT ] && echo "打包好了（不含截图）：$OUT；截图在 $D" || echo "【注意】没打包成功，原始文件在 $D"
    [ -n "$ok" ] || stop "没有还原干净，备份还在 $K。再运行一次 end；还不行就原样发回，不要自己改"
    rm -f $K/run $K/args.new $K/began; echo "已还原。";;
  *) sed -n 4,11p "$HERE/v225.sh";;
esac
