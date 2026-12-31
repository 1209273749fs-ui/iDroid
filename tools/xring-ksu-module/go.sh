#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.1.2 的整套测试，只有一条命令（root）。由电脑上的 Claude 经 adb 操作，也可以在手机上做：
#   sh go.sh          做下一步。它会说“现在请你做”什么；做完再运行同一条命令，直到显示“全部完成”
#   sh go.sh back     不小心切出 iDroid 时，回到 iOS
#   sh go.sh skip "原因"   这一步实在做不了：写下原因，跳过
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; D=/data/local/tmp/v2.1.2; APK=iDroid-v2.1.2-@COMMIT@.apk; MOD=idroid-xring-boost-v1.24.zip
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
  sleep "$1"; front
}
do_this() { # 小鱼看到的话，每次都用同样的样子
  echo; echo "======== 第 $((N + 1)) 步，现在请你做（一条一条照做） ========"; cat
  echo "-- 做完后只运行这一条：su -mm -c 'sh $HERE/go.sh'"; echo "-- 中途不小心回到安卓：su -mm -c 'sh $HERE/go.sh back'"
}
# $1 方式 $2 编号 $3 秒数 $4 应该在前台的软件（进程名）。录完核对它真的在跑；不在就作废，这一步要重做
heat() {
  front; [ -s "$D/$2.power" ] && [ ! -s "$D/$2.sum" ] && rm -f $D/$2.*
  [ -s "$D/$2.sum" ] || sh heat_test.sh "$1" $D "$2" "$3" || { on; exit 1; }
  [ -n "$4" ] || return 0
  # 类型 1 的行是进程：用量 进程号 名字。要用到 3% 以上才算在前台
  awk -v p="$4" '$1 == 1 && $2 >= 3 && index($4, p) { ok = 1 } END { exit !ok }' "$D/$2.cpu" && return 0
  on; rm -f $D/$2.*; note "$2" "作废：没有看到 $4 在运行"
  echo "【这一组作废】录的时候 $4 不在前台。请重新做这一步："; say_step "$N"; exit 1
}
# 只关显卡提速（换快核不动，这样能分清是谁的功劳），等它真的放开。最多等 10 秒
off() {
  : > $NF; n=0
  while [ $n -lt 20 ]; do
    m=0; read -r m 2>/dev/null < /sys/class/devfreq/gpufreq_core/min_freq; [ "${m:-0}" -lt 500000000 ] && return 0
    sleep 0.5; n=$((n + 1))
  done
  note 关提速 "10 秒后显卡最低频率仍是 $m"; echo "【停】显卡的最低频率没有放开（$m），把这句话发回"; on; exit 1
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
2. 安装 $APK：直接覆盖安装。不要卸载旧的，不要清数据。已经装过这一版就跳过这条。
3. 不用打开 iDroid，脚本会打开。
E
  ;;
  1) do_this <<E
1. 看屏幕：现在应该是 iOS 的桌面（有 iOS 图标）。不是的话，从屏幕最底边往上滑一下，回到 iOS 桌面。
2. 在 iOS 桌面上找到 iOS 自带的“备忘录”（黄白色图标，名字是“备忘录”）。点它。这是 iOS 里面的，不是小米的便签。
3. 点右下角的“写新备忘录”（方框加一支笔的图标），打四个字：准备开始。
4. 从屏幕最底边往上滑一下，回到 iOS 桌面。手离开屏幕。
E
  ;;
  2) do_this <<E
1. 从屏幕最底边往上滑一下，回到 iOS 桌面。
2. 点“小红书”，等它打开。停在“首页”的“发现”页（一格一格的图片）。
3. 有弹窗就点关闭。
E
  ;;
  3) do_this <<E
1. 从屏幕最底边往上滑一下，回到 iOS 桌面。
2. 点“哔哩哔哩”，等它打开。在首页点第一个普通视频（不要直播，不要番剧，不要竖屏短视频），时长要超过 3 分钟。
3. 有广告就等广告放完。确认视频正在播放，不要全屏。
4. 记住这个视频的标题开头几个字，后面还要用同一个。
E
  ;;
  4) do_this <<E
1. 暂停哔哩哔哩的视频（点一下画面，再点左下角的暂停）。
2. 从屏幕最底边往上滑一下，回到 iOS 桌面。
3. 点 iOS 的“备忘录”，打开刚才那条，另起一行，打这些字：到你了 打歌
4. 停在备忘录，不要再动屏幕。接下来由用户操作。
E
  ;;
  5) do_this <<E
1. 从屏幕最底边往上滑一下，回到 iOS 桌面。
2. 点 iOS 的“备忘录”，打开刚才那条，另起一行，打这些字：打歌结束 不用你了
3. 从屏幕最底边往上滑一下，回到 iOS 桌面，点“小红书”，在“发现”页点开任意一篇带图片的笔记。停在那篇笔记，不要动。
E
  ;;
  6) do_this <<E
1. 看刚才的两张截图（用 adb pull 拉下来看，或在手机相册外的路径打开），记下有没有从笔记退回到“发现”页。
2. 在对话里问用户一个问题，等用户回答：打歌时，前一半和后一半哪个更顺、哪个更烫？和上一版比呢？
3. 把用户的原话存进文件（把引号里换成用户说的话，不要自己编；用户没说的写“用户没说”）：
   su -mm -c 'echo "用户的原话" > $D/user.txt'
E
  ;;
  7) do_this <<E
1. 现在 iDroid 已经重新打开，这是正常的。看到 iOS 桌面后，点“哔哩哔哩”。
2. 打开第 4 步放过的同一个视频（在“我的”→“历史记录”里第一个）。
3. 确认视频正在播放，不要全屏。
E
  ;;
  esac
}
# $1：编号。谁在解码，只摆证据，不下结论：登记了没有、会话建到哪一步、安卓解码器出了几帧
decoder() {
  { echo "== 登记"; grep -a 'Android .* decoder\|decoder registration no longer' $F/ikernel.log | tail -n 8
    echo "== 会话（connected 只是接上，has started 才是真的开始解码；一行没有不能说明没用系统解码）"
    grep -a 'ikernel: video session' $F/ikernel.log | tail -n 60
    echo "== 安卓一侧（frames= 大于 0 才算出过画面）"; logcat -d -v time -s iDroidVideo:V 2>/dev/null | tail -n 80; } > $D/$1.decoder
  sed 's/^[0-9: .-]*I\/iDroidVideo[^:]*: //' $D/$1.decoder | sort | uniq -c | sort -rn | head -n 12
}
# 导航方式，和一次模拟的左边缘返回。当前页面要是小红书的一篇笔记
back_test() {
  front; { echo "navigation_mode=$(settings get secure navigation_mode)"; settings get global force_fsg_nav_bar
    cmd overlay list </dev/null 2>/dev/null | grep -i navbar; dumpsys window 2>/dev/null | grep -iE 'mNavigationBar|NavigationBar0|navigationBars' | head -n 12; } > $D/nav.txt 2>&1
  set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' ')
  [ "${1:-0}" -gt 0 ] && [ "${2:-0}" -gt 0 ] || { note 返回手势 "读不到屏幕大小，没划"; return; }
  logcat -c </dev/null >/dev/null 2>&1; screencap -p $D/back0.png
  input swipe 3 $(($2 / 2)) $(($1 / 3)) $(($2 / 2)) 220 </dev/null >/dev/null 2>&1; sleep 2; screencap -p $D/back1.png
  logcat -d -v time -s iDroidBack:V > $D/back.log 2>/dev/null; note 返回手势 "$(wc -l < $D/back.log) 行记录"
  echo "两张截图：$D/back0.png（划之前） $D/back1.png（划之后）。看完说明有没有退出那篇笔记。"
}
case $1 in
  back) front; echo "已经回到 iOS。接着做没做完的那一步："; say_step "$N"; exit 0;;
  skip) [ -n "$2" ] || { echo '要写原因：sh go.sh skip "原因"'; exit 1; }
        note "第 $((N + 1)) 步" "没测：$2"; on; next; N=$((N + 1)); [ $N -lt 8 ] && say_step $N; exit 0;;
esac
[ "$N" = 0 ] && [ ! -e $D/told ] && { : > $D/told; say_step 0; exit 0; }
case $N in
  0) v=$(dumpsys package $P | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2); n=$(dumpsys package $P | grep -m1 versionName | cut -d= -f2)
     on; rm -f $F/video.off
     if ! tail -n 400 /data/local/tmp/idroid-boost.log 2>/dev/null | grep 'idroid-boostd v' | tail -n 1 | grep -q 'v1\.24' || ! [ -d "/proc/$(cat /data/local/tmp/idroid-boostd.pid 2>/dev/null)" ]; then
       mkdir -p $D/mod && unzip -oq $MOD -d $D/mod && cp start-without-install.sh $D/mod/ && sh $D/mod/start-without-install.sh || { echo "【停】模块没有启动，把上面的字原样发回"; exit 1; }
     fi
     restart 60
     b=$(head -n 1 $F/ikernel.boot)
     printf '安装 %s %s\n运行 %s\n' "$v" "$n" "$b" > $D/version.txt
     [ "$v" = "$b" ] || { echo "【停】安装的版本号 $v 和正在运行的 $b 不一样。请重新安装 $APK，再运行 sh go.sh"; exit 1; }
     { ls /data/adb/idroid-gpu-touch; settings get system screen_brightness; settings get secure navigation_mode; } > $D/state.txt 2>&1
     echo 600000 > $D/lock.want; settings get system screen_off_timeout > $D/lock.old; settings put system screen_off_timeout 600000
     note 准备 "$v $n";;
  1) heat still A1 20; note A1 桌面;;
  2) heat feed A4 30 discover; echo "现在只关掉显卡提速再录一次，不要碰屏幕"; off; heat feed C4 30 discover; on; sleep 3
     echo "再开着录一次，和第一次对照，不要碰屏幕"; heat feed A4b 30 discover; note A4C4A4b 小红书;;
  3) c=$(chip); heat still A5 30 bili; echo "解码芯片的中断次数：前 $c 后 $(chip)" | tee $D/A5.chip
     decoder A5
     note A5 哔哩哔哩;;
  4) echo "正在等用户。手机震两下就是告诉用户：到你了。你不要碰屏幕。"; buzz 2 500; wait_key; buzz 1 200
     heat play A7 30 ProductName; off; heat play C7 30 ProductName; on; buzz 3 500; note A7C7 音游;;
  5) back_test;;
  6) [ -s $D/user.txt ] || { echo "还没有 $D/user.txt。先问用户，把原话存进去。"; say_step 6; exit 1; }
     cp $F/ikernel.log $D/ikernel.A.log; cp $F/gpu-host.log $D/gpu-host.A.log
     decoder A5end > /dev/null
     : > $F/video.off; chmod 644 $F/video.off; restart 40;;
  7) c=$(chip); heat still B5 30 bili; echo "解码芯片的中断次数：前 $c 后 $(chip)" | tee $D/B5.chip; rm -f $F/video.off; note B5 "哔哩哔哩，关硬件解码"
     cp $F/ikernel.log $F/gpu-host.log $F/session.log /data/local/tmp/idroid-boost.log /data/local/tmp/idroid-thermal.log $D/ 2>/dev/null
     on; settings put system screen_off_timeout "$(cat $D/lock.old 2>/dev/null || echo 120000)"
     bad=""; for g in A1 A4 C4 A4b A5 A7 C7 B5; do [ -s $D/$g.sum ] && [ -s $D/$g.cpu ] || bad="$bad $g"; done
     [ -s $D/nav.txt ] || bad="$bad 返回手势"; [ -s $D/user.txt ] || bad="$bad 用户的话"
     for g in A1 A4 C4 A4b A5 B5 A7 C7; do [ -s $D/$g.sum ] && echo "$g $(cat $D/$g.sum)"; done | tee $D/check.txt
     cat $D/A5.chip $D/B5.chip 2>/dev/null | tee -a $D/check.txt; grep -ah 'video session\|decoder=\|frames=\|no longer' $D/A5.decoder $D/A5end.decoder | sed 's/.*iDroidVideo[^:]*: //' | sort | uniq -c | tee -a $D/check.txt
     echo "没做的：${bad:-无}" | tee -a $D/check.txt; next
     o=/sdcard/Download/v2.1.2_result.tar.gz; tar -czf $o -C /data/local/tmp --exclude=mod v2.1.2 2>/dev/null
     echo; echo "======== 全部完成 ========"; ls -l $o
     echo "1. 把 $o 交给用户（用电脑测的，拉到电脑上）。"; echo "2. 只报告上面打印的几行，不要编数字。"
     echo "3. 现在强行停止 iDroid 再打开一次，硬件解码就恢复了：su -mm -c 'am force-stop $P </dev/null >/dev/null 2>&1'"; exit 0;;
  *) echo "全部完成了，不用再运行。结果在 /sdcard/Download/v2.1.2_result.tar.gz"; exit 0;;
esac
next; N=$((N + 1)); say_step $N
