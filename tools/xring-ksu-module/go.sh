#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.1.4 的整套测试，只有一条命令（root）。由电脑上的 Claude 经 adb 操作，也可以在手机上做：
#   sh go.sh          做下一步。它会说“现在请你做”什么；做完再运行同一条命令，直到显示“全部完成”
#   sh go.sh back     不小心切出 iDroid 时，回到 iOS
#   sh go.sh skip "原因"   这一步实在做不了：写下原因，跳过
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; D=/data/local/tmp/v2.1.4; APK=iDroid-v2.1.4-e6d4bcaf.apk; MOD=idroid-xring-boost-v1.26.zip
NC=/data/adb/idroid-no-cores; NF=/data/adb/idroid-no-gpu-floor
[ "$(id -u)" = 0 ] || { echo "不是 root。请运行：su -mm -c 'sh $HERE/go.sh'"; exit 1; }
mkdir -p $D; PERF=4; export PERF
N=$(cat $D/step 2>/dev/null || echo 0)
note() { printf '%s\t%s\t%s\n' "$(date '+%H:%M:%S')" "$1" "$2" >> $D/results.tsv; }
next() { echo $((N + 1)) > $D/step; }
buzz() { i=0; while [ $i -lt "$1" ]; do cmd vibrator_manager synced -f oneshot "$2" </dev/null >/dev/null 2>&1; sleep 0.9; i=$((i + 1)); done; }
infront() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/"; }
front() {
  infront && return 0
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1
  n=0; while [ $n -lt 10 ]; do sleep 1; infront && { sleep 2; return 0; }; n=$((n + 1)); done
  echo "【停】iDroid 不在屏幕最前面，也叫不回来。把这句话告诉用户，请用户点一下手机桌面上的 iDroid 图标，再运行 sh go.sh"; exit 1
}
# 强行停止再打开，等到 iOS 桌面出来
restart() {
  am force-stop $P </dev/null >/dev/null 2>&1; sleep 12
  l=$(wc -l < $F/session.log 2>/dev/null || echo 0)
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1; echo "正在重新打开 iDroid，约 1 分钟，请等着……"
  n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
  [ $n -lt 150 ] || { echo "【停】2 分半了 iOS 桌面还没出来。看一下手机屏幕，把看到的写下来，再运行一次 sh go.sh"; exit 1; }
  read -r t x < /proc/uptime; echo "${t%.*}" > $D/opened; sleep "$1"; front
}
do_this() { # 操作的人看到的话，每次都用同样的样子
  echo; echo "======== 第 $((N + 1)) 步，现在请你做（一条一条照做） ========"; cat
  echo "-- 做完后只运行这一条：su -mm -c 'sh $HERE/go.sh'"; echo "-- 中途不小心回到安卓：su -mm -c 'sh $HERE/go.sh back'"
}
# $1 方式 $2 编号 $3 秒数 $4 应该在前台的软件（进程名）。录完核对它真的在跑；不在就作废，这一步要重做
heat() {
  [ "$1" = play ] || cool; front; [ -s "$D/$2.power" ] && [ ! -s "$D/$2.sum" ] && rm -f $D/$2.*
  [ -s "$D/$2.sum" ] || sh heat_test.sh "$1" $D "$2" "$3" || { on; exit 1; }
  [ -n "$4" ] || return 0
  # 类型 1 的行是进程：用量 进程号 名字。要用到 3% 以上才算在前台
  awk -v p="$4" '$1 == 1 && $2 >= 3 && index($4, p) { ok = 1 } END { exit !ok }' "$D/$2.cpu" && return 0
  on; rm -f $D/$2.*; note "$2" "作废：没有看到 $4 在运行"
  echo "【这一组作废】录的时候 $4 不在前台。请重新做这一步："; say_step "$N"; exit 1
}
# 电池太热时系统自己会降速，录出来的数不能比。44 度以上先歇着，最多 4 分钟；47 度以上不再录
warmth() { dumpsys battery 2>/dev/null | awk '$1 == "temperature:" { print $2; exit }'; }
cool() {
  n=0; w=$(warmth)
  while [ "${w:-0}" -ge 440 ] && [ $n -lt 16 ]; do [ $n = 0 ] && echo "电池 $((w / 10)) 度，歇一会儿再录，不要碰屏幕……"; sleep 15; n=$((n + 1)); w=$(warmth); done
  note 温度 "${w:-读不到}（十分之一度），歇了 $((n * 15)) 秒"
  [ "${w:-0}" -lt 470 ] || { echo "【停】电池 $((w / 10)) 度，太烫了。告诉用户把手机放凉（不要插充电线），10 分钟后再运行同一条命令"; on; exit 1; }
}
# 视频日志只看从这里往后的，前面别的软件放过的不算
mark() { wc -l < $F/ikernel.log > $D/mark 2>/dev/null; logcat -c </dev/null >/dev/null 2>&1; }
# 打完歌手离开后，提速有没有慢慢放手，再点屏幕时是不是只给一半。每秒记一次
rest() {
  i=0; while [ $i -lt "$1" ]; do echo "$(date +%H:%M:%S) $2 $(cat /data/adb/idroid-floor.state 2>/dev/null) 现在 $(cat /sys/class/devfreq/gpufreq_core/cur_freq 2>/dev/null)"; sleep 1; i=$((i + 1)); done >> $D/rest.txt
}
# iOS 刚打开的几分钟里后台在忙，录出来偏高：等到打开后满 $1 秒
calm() {
  read -r t x < /proc/uptime; from=$(cat $D/opened 2>/dev/null || echo 0); left=$((from + $1 - ${t%.*}))
  [ $left -gt 0 ] && [ $left -le "$1" ] && { echo "iOS 刚打开，后台还在忙，等 $left 秒再录，不要碰屏幕……"; sleep $left; }
}
on() { rm -f $NC $NF; }
chip() { grep -i vdec /proc/interrupts | awk '{ for (k = 2; k <= NF; k++) if ($k ~ /^[0-9]+$/) t += $k } END { print t + 0 }'; }
# 用户按音量减键才继续。只看有音量键的设备，触摸屏除外
wait_key() {
  K=$(getevent -pl 2>/dev/null | awk '/^add device/ { if (d != "" && k && !t) print d; d = $NF; k = t = 0 } /KEY_VOLUMEDOWN/ { k = 1 } /ABS_MT_/ { t = 1 } END { if (d != "" && k && !t) print d }')
  [ -n "$K" ] || { echo "找不到音量键，改为等 25 秒后直接开始"; sleep 25; return 0; }
  f=$D/key.$$; rm -f $f; pids=""
  for d in $K; do ( while [ ! -e $f ]; do timeout 20 getevent -lc 1 "$d" 2>/dev/null | grep -q 'KEY_VOLUMEDOWN.*DOWN' && : > $f; done ) & pids="$pids $!"; done
  n=0; while [ ! -e $f ] && [ $n -lt 360 ]; do sleep 0.5; n=$((n + 1)); done
  r=1; [ -e $f ] && r=0; : > $f; kill $pids 2>/dev/null; rm -f $f
  [ $r = 0 ] || { echo "用户 3 分钟没有按音量减键。这不是出错：再运行一次同一条命令，继续等。"; exit 0; }
}
# 每一步的开头是“上一次请你做的事”做完后要跑的，结尾说下一件事
say_step() {
  case $1 in
  0) do_this <<E
1. 确认手机没有插充电线，没有装散热背夹，内屏是展开的。
2. $APK 应该已经由用户装好。没装就请用户装：直接覆盖安装，不要卸载旧的，不要清数据。
3. 不用打开 iDroid，脚本会打开。
E
  ;;
  1) do_this <<E
1. 在 iOS 桌面点“小红书”，等它打开。停在“首页”的“发现”页（一格一格的图片）。
2. 有弹窗就点关闭。
E
  ;;
  2) do_this <<E
1. 从屏幕最底边往上滑一下，回到 iOS 桌面。
2. 点“哔哩哔哩”，等它打开。在首页点第一个普通视频（不要直播，不要番剧，不要竖屏短视频），时长要超过 3 分钟。有广告就等广告放完。
3. 点开后马上看一眼：画面几秒出来？然后把进度条往后拖三次，返回，点开另一个视频看 5 秒，再返回，点开第一个。
   把进度条拖到中间，看 5 秒：画面有没有花屏、绿屏、黑屏、卡住不动。记下来。
4. 把进度条拖回最开头，确认视频正在播放，不要全屏。记住这个视频的标题开头几个字，下一步还要用同一个。
E
  ;;
  3) do_this <<E
1. 现在 iDroid 已经重新打开（这次关掉了硬件解码），这是正常的。看到 iOS 桌面后，点“哔哩哔哩”。
2. 打开刚才放过的同一个视频（在“我的”→“历史记录”里第一个）。
3. 把进度条拖回最开头，确认视频正在播放，不要全屏。
E
  ;;
  4) do_this <<E
1. 暂停视频，从屏幕最底边往上滑一下，回到 iOS 桌面。
2. 点 iOS 的“设置”，点“通用”，再点“关于本机”。停在这一页，不要动。
E
  ;;
  5) do_this <<E
1. 看刚才的两张截图，记下有没有从“关于本机”退回“通用”。截图里有手机资料，不要放进仓库。
2. 从屏幕最底边往上滑一下，回到 iOS 桌面。
3. 在对话里告诉用户两件事：“到你了。先用三根手指在 iOS 桌面上左右横着划几下，再用手掌擦几下屏幕，看会不会变成左右两半。然后打开音游，选一首 2 分钟以上的歌，开始后按一下音量减键，打到手机连震三下；然后手离开屏幕 20 秒，等手机再连震两下，再随便点屏幕 5 秒。”
4. 不要再碰屏幕，接着运行同一条命令，它会等用户按键。
E
  ;;
  6) do_this <<E
1. 在对话里问用户，等用户回答：三根手指横划、手掌擦屏幕，还会不会变成半屏？打歌顺不顺、烫不烫？看视频、刷小红书和上一版比呢？
2. 把用户的原话存进文件（把引号里换成用户说的话，不要自己编；用户没说的写“用户没说”）：
   su -mm -c 'echo "用户的原话" > $D/user.txt'
E
  ;;
  esac
}
# $1：编号。谁在解码，只摆证据，不下结论：登记了没有、会话建到哪一步、安卓解码器出了几帧
decoder() {
  { echo "== 登记"; grep -aE 'Android .* decoder|decoder registration no longer|not opened at' $F/ikernel.log | tail -n 24
    echo "== 会话（connected 只是接上，has started 是手机开始解码，goes on 只是苹果的解码器启动了，pictures … took 1、60 才说明它真的在解；这一页里自动播放的预览也算在内；一行没有不能说明没用系统解码）"
    m=$(cat $D/mark 2>/dev/null || echo 0); tail -n +$((m + 1)) $F/ikernel.log | grep -a 'ikernel: video session' | tail -n 300
    echo "== 安卓一侧（frames= 大于 0 才算出过画面）"; logcat -d -v time -s iDroidVideo:V 2>/dev/null | tail -n 200; } > $D/$1.decoder
  sed 's/^[0-9: .-]*I\/iDroidVideo[^:]*: //' $D/$1.decoder | sort | uniq -c | sort -rn | head -n 12
}
# 小米三指手势现在的值。在 iOS 里前三个应该是 none，回到安卓应该和原来一样
gestures() {
  { echo "== $1 $(date +%H:%M:%S)"; for k in horizontal_ltr horizontal_rtl long_press up down; do echo "$k=$(settings get system three_gesture_$k </dev/null 2>/dev/null)"; done; } >> $D/gestures.txt
}
# 显卡驱动认不认自定义采样点（绝区零的网点），一行就够
positions() { grep -a 'm2v-positions' $F/gpu-host.log | tail -n 1; cmd gpu vkjson </dev/null 2>/dev/null | grep -iE 'sample_locations|unified_image_layouts|"driverInfo"|"driverName"|robustness2' | head -n 12; }
# 导航方式，和一次模拟的返回。当前页面要是 iOS 设置里的“关于本机”
back_test() {
  front; { echo "navigation_mode=$(settings get secure navigation_mode)"; settings get global force_fsg_nav_bar
    cmd overlay list </dev/null 2>/dev/null | grep -i navbar; dumpsys window 2>/dev/null | grep -iE 'mNavigationBar|NavigationBar0|navigationBars' | head -n 12; } > $D/nav.txt 2>&1
  set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' ')
  [ "${1:-0}" -gt 0 ] && [ "${2:-0}" -gt 0 ] || { note 返回手势 "读不到屏幕大小，没划"; return; }
  logcat -c </dev/null >/dev/null 2>&1; screencap -p $D/back0.png
  # 上一版从屏幕最左边划，没有退回。分栏页面里右边那一栏才是“关于本机”，这次在它里面往右划
  input swipe $(($1 / 2)) $(($2 / 2)) $(($1 * 92 / 100)) $(($2 / 2)) 220 </dev/null >/dev/null 2>&1; sleep 2; screencap -p $D/back1.png
  logcat -d -v time -s iDroidBack:V > $D/back.log 2>/dev/null; note 返回手势 "$(wc -l < $D/back.log) 行记录"
  echo "两张截图：$D/back0.png（划之前） $D/back1.png（划之后）。看完说明有没有退回“通用”。"
}
case $1 in
  back) front; echo "已经回到 iOS。接着做没做完的那一步："; say_step "$N"; exit 0;;
  skip) [ -n "$2" ] || { echo '要写原因：sh go.sh skip "原因"'; exit 1; }
        note "第 $((N + 1)) 步" "没测：$2"; on
        [ "$N" = 2 ] && { : > $F/video.off; chmod 644 $F/video.off; restart 20; calm 120; }  # 下一步要的是关掉硬件解码的
        [ "$N" = 3 ] && rm -f $F/video.off
        next; N=$((N + 1)); [ $N -lt 7 ] && say_step $N; exit 0;;
esac
[ "$N" = 0 ] && [ ! -e $D/told ] && { : > $D/told; say_step 0; exit 0; }
case $N in
  0) [ -s $D/gestures.txt ] || gestures 原来的   # 赶在换模块之前。旧模块不动手势，新模块已经在跑时 iDroid 不能在前台
     v=$(dumpsys package $P | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2); n=$(dumpsys package $P | grep -m1 versionName | cut -d= -f2)
     on; rm -f $F/video.off $F/video.copy
     if ! tail -n 400 /data/local/tmp/idroid-boost.log 2>/dev/null | grep 'idroid-boostd v' | tail -n 1 | grep -q 'v1\.26' || ! [ -d "/proc/$(cat /data/local/tmp/idroid-boostd.pid 2>/dev/null)" ]; then
       mkdir -p $D/mod && unzip -oq $MOD -d $D/mod && cp start-without-install.sh $D/mod/ && sh $D/mod/start-without-install.sh || { echo "【停】模块没有启动，把上面的字原样发回"; exit 1; }
     fi
     restart 60
     b=$(head -n 1 $F/ikernel.boot)
     printf '安装 %s %s\n运行 %s\n' "$v" "$n" "$b" > $D/version.txt
     [ "$v" = "$b" ] || { echo "【停】安装的版本号 $v 和正在运行的 $b 不一样。请重新安装 $APK，再运行 sh go.sh"; exit 1; }
     { ls /data/adb/idroid-gpu-touch; settings get system screen_brightness; settings get secure navigation_mode; } > $D/state.txt 2>&1
     echo 600000 > $D/lock.want; settings get system screen_off_timeout > $D/lock.old; settings put system screen_off_timeout 600000
     gestures 在iOS里; calm 180; gestures 在iOS里3分钟后; note 准备 "$v $n";;
  1) heat feed A4 30 discover; note A4 小红书; mark;;
  2) c=$(chip); heat still A5 30 bili; echo "解码芯片的中断次数：前 $c 后 $(chip)" | tee $D/A5.chip
     screencap -p $D/A5.png; echo "截图 $D/A5.png：看视频画面正不正常"
     decoder A5; note A5 哔哩哔哩
     cp $F/ikernel.log $D/ikernel.A.log; cp $F/gpu-host.log $D/gpu-host.A.log
     : > $F/video.off; chmod 644 $F/video.off; restart 20; calm 120;;  # 先等够，再请人放视频：不然录到的是视频中间
  3) c=$(chip); heat still B5 30 bili; echo "解码芯片的中断次数：前 $c 后 $(chip)" | tee $D/B5.chip; rm -f $F/video.off; note B5 "哔哩哔哩，关硬件解码";;
  4) back_test;;
  5) echo "正在等用户。手机震两下就是告诉用户：到你了。你不要碰屏幕。"; buzz 2 500; wait_key; buzz 1 200
     heat play A7 40 ProductName; buzz 3 500; rest 20 歇着; buzz 2 500; rest 6 又点; note A7 音游;;
  6) [ -s $D/user.txt ] || { echo "还没有 $D/user.txt。先问用户，把原话存进去。"; say_step 6; exit 1; }
     cp $F/ikernel.log $F/gpu-host.log $F/session.log /data/local/tmp/idroid-boost.log /data/local/tmp/idroid-thermal.log $D/ 2>/dev/null
     positions > $D/positions.txt 2>&1
     input keyevent HOME </dev/null >/dev/null 2>&1; sleep 14; gestures 回到安卓后; front
     on; rm -f $F/video.off $F/video.copy; settings put system screen_off_timeout "$(cat $D/lock.old 2>/dev/null || echo 120000)"
     bad=""; for g in A4 A5 B5 A7; do [ -s $D/$g.sum ] && [ -s $D/$g.cpu ] || bad="$bad $g"; done
     [ -s $D/nav.txt ] || bad="$bad 返回手势"; [ -s $D/user.txt ] || bad="$bad 用户的话"
     for g in A4 A5 B5 A7; do [ -s $D/$g.sum ] && echo "$g $(cat $D/$g.sum)"; done | tee $D/check.txt
     cat $D/A5.chip $D/B5.chip 2>/dev/null | tee -a $D/check.txt; grep -ahE 'video session|decoder=|frames=|asked|No compatible|no longer|not opened at' $D/A5.decoder | sed 's/.*iDroidVideo[^:]*: //' | sort | uniq -c | tee -a $D/check.txt
     cat $D/positions.txt $D/gestures.txt $D/rest.txt 2>/dev/null | tee -a $D/check.txt
     same=$(awk '/^== 原来的/ { a = 1; next } /^== 回到安卓后/ { a = 2; next } /^==/ { a = 0 } a == 1 { x = x $0 " " } a == 2 { y = y $0 " " } END { print (x != "" && x == y) ? "一样" : "不一样" }' $D/gestures.txt)
     echo "手势设置回到安卓后和原来：$same" | tee -a $D/check.txt
     echo "没做的：${bad:-无}" | tee -a $D/check.txt; next
     o=/sdcard/Download/v2.1.4_result.tar.gz; tar -czf $o -C /data/local/tmp --exclude=mod --exclude=back0.png --exclude=back1.png --exclude=A5.png v2.1.4 2>/dev/null
     echo; echo "======== 全部完成 ========"; ls -l $o
     echo "1. 把 $o 交给用户（用电脑测的，拉到电脑上）。"; echo "2. 只报告上面打印的几行，不要编数字。"
     echo "3. 现在强行停止 iDroid 再打开一次，硬件解码就恢复了：su -mm -c 'am force-stop $P </dev/null >/dev/null 2>&1'"; exit 0;;
  *) echo "全部完成了，不用再运行。结果在 /sdcard/Download/v2.1.4_result.tar.gz"; exit 0;;
esac
next; N=$((N + 1)); say_step $N
