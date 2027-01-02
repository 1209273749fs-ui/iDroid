#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v2.2.6：四组对照、控制中心、水平仪、外屏方向锁、多层显示的探测（root）。
#   sh v226.sh ready                 开始前核对：版本、模块、旋转设置、有没有上次没还原的
#   sh v226.sh group A|B|C|D|A2 X Y    自动测一组，约 3 分半，不要碰手机。X Y 是 iOS 桌面上“设置”图标的中心（screencap 里的像素）
#   sh v226.sh open 普通|4层|4层转   用这种参数重新打开 iDroid，约 1 分半，打完“好了”才能往下做
#   sh v226.sh hold 名字             用户手里拿着手机时，记下方向、锁、加速度，截一张图，约 3 秒
#   sh v226.sh see 名字              录眼前的游戏或视频 30 秒
#   sh v226.sh end                   还原参数、打包、出结果
# 名字只用小写字母和数字。每条都是跑完才返回，断线了重新运行那一条就行（同名会覆盖）。
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
# v234.sh shares the same backup/restore code. Do not take an arbitrary path from the environment.
REV=v2.2.6
[ "${0##*/}" = v234.sh ] && REV=v2.3.4
[ "${0##*/}" = v235.sh ] && REV=v2.3.5
[ "${0##*/}" = v236.sh ] && REV=v2.3.6
[ "${0##*/}" = v237.sh ] && REV=v2.3.7
[ "${0##*/}" = v238.sh ] && REV=v2.3.8
[ "${0##*/}" = v239.sh ] && REV=v2.3.9
[ "${0##*/}" = v2310.sh ] && REV=v2.3.10
[ "${0##*/}" = v2311.sh ] && REV=v2.3.11
[ "${0##*/}" = v2312.sh ] && REV=v2.3.12
[ "${0##*/}" = v2313.sh ] && REV=v2.3.13
[ "${0##*/}" = v2314.sh ] && REV=v2.3.14
[ "${0##*/}" = v2315.sh ] && REV=v2.3.15
allocation_events() { [ "$REV" = v2.3.15 ] || [ "$REV" = v2.3.14 ] || [ "$REV" = v2.3.13 ] || [ "$REV" = v2.3.11 ] || [ "$REV" = v2.3.12 ]; }
recent_slabs() { [ "$REV" = v2.3.10 ] || allocation_events; }
P=dev.idroid.panel; F=/data/data/$P/files/duo; T=/data/local/tmp; OUT=/sdcard/Download/${REV}_result.tar.gz
K=$T/$REV.keep   # 要还原的东西和这一轮的目录名，还原成功才删
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/v226.sh …'"; exit 1; }
quiet() { "$@" </dev/null >/dev/null 2>&1; }
stop() { echo "【停】$*"; exit 1; }
[ ! -e "$T/v2.3.1.keep/args.ok" ] || stop "v2.3.1 参数还没还原"
[ ! -e "$T/v2.3.2.keep/args.ok" ] || stop "v2.3.2 参数还没还原"
[ ! -e "$T/v2.3.0.keep/args.ok" ] || stop "v2.3.0 参数还没还原"
[ ! -e "$T/v2.3.3.keep/args.ok" ] || stop "v2.3.3 参数还没还原"
for other in v2.2.6 v2.3.4 v2.3.5 v2.3.6 v2.3.7 v2.3.8 v2.3.9 v2.3.10 v2.3.11 v2.3.12 v2.3.13 v2.3.14 v2.3.15; do
    [ "$REV" = "$other" ] || [ ! -e "$T/$other.keep/args.ok" ] || stop "$other 参数还没还原"
done
mkdir -p $K || stop "建不了 $K"
# 每一轮一个新目录，不和上一轮的混在一起。
[ -s $K/run ] || echo "$REV-$(date +%m%d-%H%M%S)" > $K/run
RUN=$(cat $K/run 2>/dev/null); case $RUN in "$REV"-[0-9][0-9][0-9][0-9]-[0-9][0-9][0-9][0-9][0-9][0-9]) ;; *) stop "写不了 $K/run（存储满了？）";; esac
D=$T/$RUN; mkdir -p $D || stop "建不了 $D"
# 参数文件：先备份、核对一致，才改；还原、核对一致，才删备份。
FILES="ikernel.args gpu-host.args display.early motion.log"
args_keep() {
  [ -e $K/args.ok ] && return
  rm -rf $K/was; mkdir -p $K/was || stop "建不了备份目录，什么都没改"
  for x in $FILES; do
    if [ -e $F/$x ]; then cp $F/$x $K/was/$x && cmp -s $F/$x $K/was/$x || stop "备份 $x 失败，什么都没改"
    else : > $K/was/$x.none; [ -e $K/was/$x.none ] || stop "写不了备份，什么都没改"; fi
  done
  sync; : > $K/args.ok; [ -e $K/args.ok ] || stop "写不了备份，什么都没改"
}
args_back() {
  [ -e $K/args.ok ] || return 0
  left=
  for x in $FILES; do
    if [ -e $K/was/$x.none ]; then rm -f $F/$x; [ ! -e $F/$x ] || left="$left $x"
    else cat $K/was/$x > $F/$x; cmp -s $F/$x $K/was/$x || left="$left $x"; fi
  done
  [ -z "$left" ] || { echo "【注意】没还原好：$left"; return 1; }
  rm -f $K/args.ok; rm -rf $K/was
}
put() { # 文件 一行一个参数…：原来的内容后面加上这些
  f=$1; shift; { cat $K/was/$f 2>/dev/null; echo; for x in "$@"; do echo "$x"; done; } > $K/args.new
  cat $K/args.new > $F/$f; cmp -s $K/args.new $F/$f || stop "$f 没写进去（存储满了？），运行 end 还原"
  chown "$(stat -c %u:%g $F)" $F/$f; chmod 600 $F/$f; chcon --reference=$F $F/$f 2>/dev/null
}
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || stop "iDroid 不在屏幕最前面"; }
size() { set -- $(dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' '); W=${1:-0}; H=${2:-0}; [ $W -gt 0 ] && [ $H -gt 0 ] || stop "读不到屏幕大小"; }
name() { case $1 in ''|*[!a-z0-9]*) stop "名字只用小写字母和数字，比如 notes";; esac; }
# Watch only new records. Include a partial final line again on the next poll.
plane_error() {
  local file="$1" offset="$2" length
  length=$(wc -c < "$file" 2>/dev/null) || return 1
  [ "$length" -ge "$offset" ] || offset=0
  tail -c +$((offset + 1)) "$file" 2>/dev/null | grep -aqE 'planes: (GL retry|GL reset|output allocation failed|delivery stalled)'
}
lines() { wc -l < "$1" 2>/dev/null || echo 0; }
# 重新打开会盖掉上一次的日志：先另存。
keep() { cp $F/ikernel.log $D/ikernel.$(cat $D/mode 2>/dev/null || echo first).log 2>/dev/null; cp $F/gpu-host.log $D/gpu-host.$(cat $D/mode 2>/dev/null || echo first).log 2>/dev/null; }
# Xring exports microamps and microvolts, including at near-zero current.
power() {
  local i v status
  i=$(cat /sys/class/power_supply/battery/current_now 2>/dev/null)
  v=$(cat /sys/class/power_supply/battery/voltage_now 2>/dev/null)
  status=$(cat /sys/class/power_supply/battery/status 2>/dev/null)
  echo "$i $v $status" >> "$D/$1.battery"
  awk -v i="$i" -v v="$v" 'BEGIN {
    if (i !~ /^-?[0-9]+$/ || v !~ /^[0-9]+$/ || v < 2000000 || v > 6000000) {print "NA"; exit}
    if (i < 0) i = -i
    printf "%.3f\n", i * v / 1e12
  }'
}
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
# $1：记号。其余见各组。重新打开 iDroid，等 iOS 桌面稳定。
# SessionLog discards its first half above 64 KiB; line offsets aren't stable.
shown_key() {
  awk -F '\t' '$2 ~ /^app [0-9]+$/ && $3=="shown" { key=$1 " " $2 } END { print key }' "$1" 2>/dev/null
}
new_shown() {
  key=$(shown_key "$1") || return 1
  case "$3" in ""|*[!0-9]*) return 1;; esac
  [ "$key" != "$2" ] && [ "${key##* }" = "$3" ]
}
start() {
  m=$1; keep; echo $m > $D/mode; quiet am force-stop $P; sleep 10
  : > $K/began; previous_shown=$(shown_key "$F/session.log" || :); quiet am start -n $P/.MainActivity
  n=0; while [ $n -lt 150 ]; do new_shown "$F/session.log" "$previous_shown" "$(pidof "$P")" && break; sleep 1; n=$((n + 1)); done
  [ $n -lt 150 ] || stop "2 分半了 iOS 桌面还没出来"
  n2=0; while [ ! $F/root/private/var/idroid/home-ready -nt $K/began ]; do [ $n2 -lt 60 ] || stop "iOS 桌面一直没准备好"; sleep 1; n2=$((n2 + 1)); done
  sleep 40; front
}
begin() {
  [ ! -e $F/planes.off ] || stop "已有 planes.off，不改动"
  [ -d $F ] || stop "没找到 iDroid 的数据"
  [ -e $K/args.ok ] || { grep -qE -e '--log|--planes|--home-log' $F/ikernel.args 2>/dev/null && stop "$F/ikernel.args 里已有会影响测试的参数，原样发回，不要自己删"; }
  args_keep
}
home() { front; quiet input swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H * 50 / 100)) 180; }
mark_logs() { k=$(lines $F/ikernel.log); g=$(lines $F/gpu-host.log); [ -s sample_clocks.sh ] && { sh sample_clocks.sh $D/$1.clocks $2 & c=$!; }; }
take_logs() { # 名字：这一段的画面、显卡频率和合并统计
  sleep 1; [ -n "$c" ] && wait $c; c=
  tail -n +$((k + 1)) $F/ikernel.log | grep -aE 'frames: |come late' > $D/$1.frames; tail -n +$((g + 1)) $F/gpu-host.log | grep -aE 'gpu work|the display:|rvg-fuse|m2v-costs' > $D/$1.gpu
  { frames $D/$1.frames "$1"; awk -v n="$1" 'NR > 1 { c++; t += $2; if ($2 >= 1400) f++ } END { if (c) printf "%s：显卡平均 %d MHz，全速占 %d%%\n", n, t / c, f * 100 / c }' $D/$1.clocks 2>/dev/null
    grep -aoE '[0-9]+ passes put together.*' $D/$1.gpu | tail -n 1; } | tee -a $D/groups.txt
}
case $1 in
  ready)
    bad=; [ -e $K/args.ok ] && bad="$bad；上次没还原，先运行 end"
    v=$(dumpsys package $P </dev/null 2>/dev/null | grep -m1 -o 'versionName=.*'); echo "安装包 $v；SHA-256 $(sha256sum "$(pm path $P </dev/null | head -1 | cut -d: -f2)" | cut -d' ' -f1)"
    b=$(grep 'idroid-boostd v' $T/idroid-boost.log | tail -n 1); echo "模块 $b"; expected=v1.28
    [ "$REV" != v2.2.6 ] && expected=v1.37
    [ "$REV" != v2.2.6 ] && [ -e /data/adb/idroid-no-memory-priority ] && bad="$bad；内存让路开关已停用"
    p=$(cat $T/idroid-boostd.pid 2>/dev/null); [ -n "$p" ] && [ -d /proc/$p ] || bad="$bad；模块没在运行"
    # Rotation can remove the startup line. Verify the running shell's open script.
    if [ -z "$b" ] && [ "$expected" = v1.37 ]; then
      case "$p" in ''|*[!0-9]*) stop "模块 PID 无效";; esac
      for fd in /proc/$p/fd/*; do
        [ "$(readlink "$fd")" = /data/adb/idroid-xring-boost/idroid-boostd.sh ] || continue
        if [ "$(sha256sum "$fd" | cut -d' ' -f1)" = 9c49a0ea526fb57d5f59ff29cccf9d685e54245b9c695a0ad100c327492c8209 ]; then
          b="idroid-boostd v1.37 verified"
        fi
      done
    fi
    case "$b" in *"idroid-boostd $expected "*) ;; *) bad="$bad；运行着的模块不是 $expected";; esac
    for x in accelerometer_rotation accelerometer_rotation_inner accelerometer_rotation_outer; do [ "$(settings get system $x </dev/null)" = 1 ] || bad="$bad；$x 不是 1"; done
    for x in display.early gpu-host.args mesh.original boot.safe planes.off bars.swipe refresh.fixed images.inplace video.on; do [ -e $F/$x ] && bad="$bad；已有开关文件 $x"; done
    for x in idroid-no-gpu-floor idroid-no-catch-up idroid-no-cores idroid-no-own-group; do [ -e /data/adb/$x ] && bad="$bad；已有模块开关 $x"; done
    [ -e /data/adb/idroid-gpu-touch ] || bad="$bad；触摸提频没打开（/data/adb/idroid-gpu-touch）"
    echo "别的提速程序（只记录，不要停）：$(ps -A -o NAME,ARGS 2>/dev/null | grep -E 'touchboost|dshboost' | grep -v grep | tr '\n' ';')"
    [ -z "$bad" ] || stop "${bad#；}"
    echo "可以开始";;
  group)
    case $2 in A|A2) a='等前一张：开，显卡让路：开（平时）';; B) a='等前一张：关，显卡让路：开';; C) a='等前一张：开，显卡让路：关';; D) a='等前一张：关，显卡让路：关';; *) stop "group 后面写 A、B、C、D 或 A2";; esac
    X=$3; Y=$4; case "$X$Y" in ''|*[!0-9]*) stop "要写“设置”图标的位置，比如 group A 1210 1820";; esac; [ -n "$Y" ] || stop "少写了 Y"
    size; [ $W -ge 1500 ] && [ $H -ge 1500 ] || stop "要展开手机"; [ $X -gt 20 ] && [ $X -lt $((W - 20)) ] && [ $Y -gt 20 ] && [ $Y -lt $((H - 20)) ] || stop "图标位置不在屏幕里（屏幕 ${W}x$H）"
    w=0; while t=$(warm); [ "${t:-0}" -gt 400 ] && [ $w -lt 60 ]; do sleep 2; w=$((w + 1)); done; [ "${t:-0}" -le 400 ] || stop "电池 $t，放凉到 40 度以下再做这一组"
    begin; grp=$(echo $2 | tr A-D a-d); put ikernel.args --log frames --home-log
    rm -f $F/gpu-host.args $F/display.early
    [ -e $K/was/gpu-host.args ] && put gpu-host.args
    case $2 in C|D) put gpu-host.args --env M2V_QUEUE_PRIORITY=normal;; esac
    case $2 in B|D) : > $F/display.early; chown "$(stat -c %u:%g $F)" $F/display.early; [ -e $F/display.early ] || stop "写不了 display.early";; esac
    start $grp; logcat -c 2>/dev/null
    grep -aqE -e '--home-log is on' $F/ikernel.log || stop "参数没生效，不用往下测"
    echo "== $2 组 $(date +%H:%M:%S) $a；电池 $t" | tee -a $D/groups.txt
    size; home; sleep 2
    mark_logs cc$grp 24; j=1; while [ $j -le 6 ]; do
      front; quiet input swipe $((W * 95 / 100)) 2 $((W * 95 / 100)) $((H * 65 / 100)) 450
      [ $j = 6 ] && { sleep 1; screencap -p $D/cc$grp.png; }; sleep 1.2; home; sleep 1.2; j=$((j + 1))
    done; take_logs cc$grp
    sleep 12; mark_logs app$grp 30; j=1; while [ $j -le 6 ]; do
      front; quiet input tap $X $Y; sleep 1.6; [ $j = 6 ] && screencap -p $D/app$grp.png; home; sleep 1.6; j=$((j + 1))
    done; take_logs app$grp
    logcat -d -s iDroid:I 2>/dev/null | grep -E 'display link' > $D/$grp.link; grep -aE 'waited for the GPU before' $D/$grp.link | tail -n 2 | sed 's/.*display link/display link/' | tee -a $D/groups.txt
    echo "$2 组做完了，截图 cc$grp.png 应该是控制中心，app$grp.png 应该是“设置”" | tee -a $D/groups.txt;;
  open)
    trace=$3
    case "$trace" in pause) [ "$REV" = v2.3.13 ] || stop "requires v2313";; reserve) [ "$REV" = v2.3.13 ] || [ "$REV" = v2.3.12 ] || stop "requires v2312";; events|split) allocation_events || stop "requires v2311";; esac
    [ "$trace" != exact ] || recent_slabs || stop "exact requires v2310"
    [ "$trace" != pace ] || { [ "$REV" = v2.3.9 ] || recent_slabs; } || stop "pace requires v239"
    case $2 in
      单层) m=single; w='--home-log is on'; set -- --log frames --planes 1 --home-log;;
      默认) m=default; w='--home-log is on'; set -- --log frames --home-log;;
      普通) m=plain; w='--home-log is on'; set -- --log frames --home-log;;
      4层) m=four; w='says it has 4 layers'; set -- --log frames --planes 4;;
      4层转) m=turned; w='says it has 4 layers'; [ "$REV" != v2.2.6 ] && w='says it has 4 layers.*turns them'; set -- --log frames --planes 4r;;
      *) stop "open 后面写 普通、4层 或 4层转";;
    esac
    # The inner-screen visibility guard needs SpringBoard events in both modes.
    if { [ "$REV" = v2.3.9 ] || recent_slabs; } && [ "${CC_GRID_CHECK:-}" = 1 ] && [ "$m" = turned ]; then
      set -- "$@" --home-log
    fi
    begin; put ikernel.args "$@"; rm -f $F/gpu-host.args $F/display.early; [ -e $K/was/gpu-host.args ] && put gpu-host.args
    { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; } && [ "$trace" = bounded ] && put gpu-host.args --env IDROID_SLABS_BOUNDED=1
    { [ "$REV" = v2.3.9 ] || recent_slabs; } && [ "$trace" = pace ] && put gpu-host.args --env IDROID_SLABS_PACE=1
    [ "$REV" != v2.2.6 ] && [ "$trace" = trace ] && put gpu-host.args --trace-frames
    case "$trace" in
      pause) put gpu-host.args --env IDROID_SLABS_EVENTS=1 --env IDROID_SLABS_PAUSE=1;;
      reserve) put gpu-host.args --env IDROID_SLABS_EVENTS=1 --env IDROID_SLABS_RESERVE=1;;
      events) put gpu-host.args --env IDROID_SLABS_EVENTS=1;;
      split) put gpu-host.args --env IDROID_SLABS_EVENTS=1 --env IDROID_SLABS_SPLIT=1;;
    esac
    recent_slabs && [ "$trace" = exact ] && put gpu-host.args --env IDROID_SLABS_EXACT=1
    if { [ "$REV" = v2.3.5 ] || [ "$REV" = v2.3.6 ] || { [ "$REV" = v2.3.7 ] || { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; }; }; } && [ "$trace" = copy ]; then
      # Reims demotes repeated warnings at the same call site to debug.
      target=reims_vgpu::graphics::decode
      filter=$target=debug
      for sub in cmdbuf prepass surface_cache surface_order surface_pages work views_let_go worker; do
        filter=$filter,$target::${sub}=warn
      done
      put gpu-host.args --trace-frames --env IDROID_COPY_TIMES=1 --env "REIMS_VGPU_LOG=$filter"
    fi
    put motion.log; start $m
    grep -aqE -e "$w" $F/ikernel.log || stop "参数没生效（日志里没有“$w”），不用往下测"
    if { [ "$m" = single ] || [ "$m" = default ]; } && grep -aq 'says it has [234] layers' $F/ikernel.log; then stop "单层没生效，先 end"; fi
    grep -aE 'says it has' $F/ikernel.log | tee -a $D/opened.txt; echo "好了：$m（$n 秒出桌面）" | tee -a $D/opened.txt;;
  mark) name "$2"; front; date +%s.%N > "$D/$2.start";;
  events) name "$2"; front
    [ -s "$D/$2.start" ] || stop "先 mark 同名记号"
    { echo "== $2"
      logcat -v epoch -d -s iDroidCamera:I iDroid:I 2>/dev/null |
        awk -v since="$(cat "$D/$2.start")" '$1+0 >= since+0' |
        grep -oE 'metering point [a-f0-9]+ of [0-9]+x[0-9]+, turned [0-9]+|metering trace limit reached|metering region (none|\[[0-9, -]+\]\[[0-9, -]+\]) scan (true|false) tap [0-9]+|metering (result [0-9]+|timeout) tap [0-9]+|bottom swipe: Android cancelled the contact|Cannot update metering|system bars: a swipe|held as [1-4] .was [1-4]., display [0-9x]+ turned [0-3], sensor axes turned [0-3]'
      echo "以上从记号开始，没有输出不等于没有触摸"
    } | tee -a "$D/events.txt";;
  memory)
    { echo "== 内存 $(date +%H:%M:%S)"
      grep -E '^(MemTotal|MemAvailable|SwapFree):' /proc/meminfo
      cat /proc/pressure/memory
      for d in /sys/fs/cgroup/apps/uid_*/ios; do
        [ -r "$d/memory.current" ] || continue
        for field in current peak swap.current low; do
          [ -r "$d/memory.$field" ] && echo "$field $(cat "$d/memory.$field")"
        done
        grep -E '^(oom|oom_kill|low) ' "$d/memory.events"
      done
      grep -aoE '内存让路：请求安卓释放 [0-9]+ 个缓存应用，可用 [0-9]+ -> [0-9]+ KiB' "$T/idroid-boost.log" | tail -3
    } | tee -a "$D/events.txt";;
  push)
    { echo "== 推送 $(date +%H:%M:%S) 本次启动以来"
      grep -aoE 'push service started|memory PSI readable [01]|memory pressure marker [01]|push ipc full|push activation enqueue [1-4]|push ipc (409[79] )?[0-4] [0-9]{1,5}|push probe [1-9]|push transport (443|5223) stage [3-7]|sync error in apsd: [A-Za-z.]+ -?[0-9]{1,6}|jetsam: .*[/]apsd,' "$F/ikernel.log" |
        sed 's/^jetsam:.*/apsd 被回收/'
    } | tee -a "$D/events.txt";;
  hold) name "$2"; front; size
    { echo "== $2 $(date +%H:%M:%S) 窗口 ${W}x$H"
      echo "自动旋转（当前 内屏 外屏）：$(settings get system accelerometer_rotation </dev/null) $(settings get system accelerometer_rotation_inner </dev/null) $(settings get system accelerometer_rotation_outer </dev/null)"
      echo "iOS 外屏的旋转锁（1 是锁着）：$(cat $F/orientation-lock 2>/dev/null || echo 没有这个文件)"
      dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'mCurrentRotation=[A-Z_0-9]*'
      dumpsys sensorservice 2>/dev/null | grep -A 12 -iE 'accelerometer.*: last' | tail -n 1
      grep -a 'is held as' $F/ikernel.log | tail -n 1
      grep -aiE 'surface orientation|orientation lock' $F/ikernel.log | tail -n 4
      echo "方向锁记录：$(cat $F/orientation-lock.lifted 2>/dev/null)"; grep -a 'outer-lock' $F/session.log | tail -n 5 | cut -f1,3-
      logcat -d -s iDroid:I iDroidCamera:I 2>/dev/null | grep -E 'motion given|metering point' | tail -n 4 | sed 's/.*motion given: /送进 iOS 的：/'; } | tee -a $D/holds.txt
    screencap -p $D/$2.hold.png;;
  see) name "$2"; front; t=$(warm); [ "${t:-0}" -lt 440 ] || stop "电池 $t（44 度以上），放凉再测"
    k=$(lines $F/ikernel.log); g=$(lines $F/gpu-host.log)
    # No concurrent gesture/collector jobs: failure is logged before end restores.
    auto=0
    if [ "${3:-}" = ccauto ]; then
      [ -r "$HERE/cc_guard.sh" ] || stop "缺少 cc_guard.sh"
      . "$HERE/cc_guard.sh"
      size
      case "$2:$W:$H" in
        cc:1168:1712|innercc:2364:1672) geometry=$W:$H;;
        *) stop "屏幕和测试组不符";;
      esac
      cc_record="$D/$2.guard"
      if { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; } && [ "$2" = innercc ] && [ "${CC_GRID_CHECK:-}" = 1 ]; then
        grep -aq -- '--home-log is on' "$F/ikernel.log" || stop "未启用桌面开合记录，先 end 还原"
        echo check-home-grid
        read -r -t 15 answer && [ "$answer" = match ] || stop "内屏桌面布局未确认，先 end 还原"
        front
        echo home-grid-match >> "$cc_record"
      elif { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; } && [ "$2" = innercc ] && ! cc_home_seen "$F/ikernel.log"; then
        echo "STOP home-unconfirmed" >> "$cc_record"
        stop "未看到内屏桌面组件出现，取消本组手势，先 end 还原"
      fi
      cc_uid=$(stat -c %u /data/data/dev.idroid.panel)
      case "$cc_uid" in ""|*[!0-9]*) stop "无法核对应用内存组";; esac
      cc_group=/sys/fs/cgroup/apps/uid_$cc_uid/ios
      [ "$REV" != v2.3.8 ] && [ "$REV" != v2.3.9 ] && ! recent_slabs || cc_marker "$cc_uid" > "$D/$2.marker"
      drag_ms=450
      if { [ "$REV" = v2.3.12 ] || [ "$REV" = v2.3.13 ]; } && [ "$2" = innercc ] && [ "${4:-}" = short ] && [ "${CC_GRID_CHECK:-}" = 1 ]; then
        case "${CC_DRAG_MS:-}" in 300|600) drag_ms=$CC_DRAG_MS;; esac
      fi
      echo "$drag_ms" > "$D/$2.drag"
      cc_last_input=
      auto=1
    else
      screencap -p $D/$2.png
    fi
    b=$t; A=$(now); : > $D/$2.power; n=0; why=
    duration=30; invalid=0; watching=0
    if [ "$REV" != v2.2.6 ] && [ "$(cat "$D/mode" 2>/dev/null)" = turned ]; then
      watching=1
      [ "$2" != static4 ] || duration=60
      ko=$(wc -c < "$F/ikernel.log" 2>/dev/null || echo 0)
      go=$(wc -c < "$F/gpu-host.log" 2>/dev/null || echo 0)
    fi
    progress=0
    if [ "$auto" = 1 ]; then
      duration=40
      # Diagnostic only. End after three pairs, without padding the window.
      if [ "${4:-}" = short ]; then duration=6; fi
      if [ "$watching" = 1 ] && grep -qx -- '--trace-frames' "$F/gpu-host.args"; then
        progress=1; cc_offset=$go; cc_last=$A
      fi
    fi
    while [ $n -lt $duration ]; do
      if [ "$auto" = 1 ]; then
        if [ "$n" -ge 20 ] && awk -v a="$A" -v b="$(now)" 'BEGIN {exit !(b-a>=30)}'; then break; fi
        cc_memory "$cc_group" "check$n" >> "$cc_record" || stop "内存检查停测 $cc_reason，先 end 还原"
        cc_sample >> "$D/$2.guard" || stop "停测 $cc_reason，先 end 还原"
        if [ "$n" -lt 20 ]; then
          size
          [ "$W:$H" = "$geometry" ] || stop "屏幕尺寸改变"
          front
          cc_memory "$cc_group" "before$n" >> "$cc_record" || stop "内存检查停测 $cc_reason，先 end 还原"
          cc_input=$(now)
          if [ -n "$cc_last_input" ] && ! cc_timely "$cc_last_input" "$cc_input"; then
            echo "STOP input-gap" >> "$cc_record"
            stop "手势间隔异常，先 end 还原"
          fi
          cc_last_input=$cc_input
          if [ $((n % 2)) = 0 ]; then
            input swipe $((W*95/100)) 2 $((W*95/100)) $((H*65/100)) "$drag_ms" || stop "下拉失败"
          else
            input swipe $((W/2)) $((H-4)) $((W/2)) $((H/2)) 180 || stop "上划失败"
          fi
          cc_memory "$cc_group" "after$n" >> "$cc_record" || stop "内存检查停测 $cc_reason，先 end 还原"
        fi
      fi
      power "$2" >> $D/$2.power
      if [ "$auto" = 1 ]; then cc_settle "$REV" "$2" "${4:-}" "$n"; else sleep 1; fi
      if [ "$auto" = 1 ] && { [ "$REV" = v2.3.7 ] || { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; }; } && [ "$n" -lt 20 ]; then
        tail -n +$((k + 1)) "$F/ikernel.log" |
          grep -aoE 'touch path: ms=[0-9]+ panel=[01] active=[01] phase=[023] edge=[01] hid=[01] entered=[0-9]+ queued=[0-9]+ taken=[0-9]+ done=[0-9]+' > "$D/$2.path"
        cc_route "$D/$2.path" "$2" "$n" >> "$D/$2.guard" || stop "手势入队、屏幕或画面进度异常，先 end 还原"
        if { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; } && [ "$2" = innercc ]; then
          echo "observed $n $(now)" >> "$cc_record"
          tail -n +$((k + 1)) "$F/ikernel.log" | cc_visibility "$((n + 1))" >> "$cc_record" ||
            stop "控制中心开合未确认，先 end 还原"
        fi
      fi
      if [ "$progress" = 1 ] && [ "$n" -lt 20 ]; then
        cc_progress "$F/gpu-host.log" "$(now)" >> "$D/$2.guard" || stop "合成无进展或日志异常，先 end 还原"
      fi
      n=$((n + 1)); t=$(warm)
      [ "${t:-0}" -lt 440 ] || { why="，到 44 度提前停"; break; }
      if [ "$watching" = 1 ] && { plane_error "$F/ikernel.log" "$ko" || plane_error "$F/gpu-host.log" "$go"; }; then
        invalid=1; why="，多层交付异常提前停"; break
      fi
    done
    E=$(now)
    if [ "$auto" = 1 ]; then
      echo "ccauto $2 elapsed $A $E" >> "$D/seen.txt"
      if { [ "$REV" = v2.3.9 ] || recent_slabs; } && [ "$watching" = 1 ]; then
        # Before the 11 s tail. Keep only fixed-format stage counters.
        tail -n +$((g + 1)) "$F/gpu-host.log" |
          grep -aoE 'plane stages: swap [0-9]+ layers [0-9]+ sync\+resize [0-9]+ us render\+submit [0-9]+ us busy [01] ok [01]|plane detail: swap [0-9]+ surfaces [0-9]+ queue [0-9]+ attach [0-9]+ download [0-9]+ lock [0-9]+ setup [0-9]+ us cache [01] failed [0-9]+' > "$D/$2.stages"
      fi
      if { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; } && [ -r "$HERE/cc_slabs.awk" ]; then
        # Bound the last line before processing: the next sample may arrive during analysis.
        last_gpu=$(lines "$F/gpu-host.log")
        cc_marker "$cc_uid" >> "$D/$2.marker"
        if ! awk -v start="$g" -v finish="$last_gpu" '
          NR>finish {exit}
          /^m2v-slabs cumulative at / {
            if (NR<=start) {base=$0; next}
            if (!sent++) {if (!base) exit; print base}
            print
          }' "$F/gpu-host.log" | awk -f "$HERE/cc_slabs.awk" > "$D/$2.slabs"; then
          echo unavailable > "$D/$2.slabs"
        fi
      fi
      if [ "$REV" = v2.3.5 ] || [ "$REV" = v2.3.6 ] || { [ "$REV" = v2.3.7 ] || { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; }; }; then
        tail -n +$((g + 1)) "$F/gpu-host.log" |
          grep -aoE 'copy_us n=[0-9]+ total=[0-9]+ pages=[0-9]+ writers=[0-9]+ copy=[0-9]+ wait=(-1|[0-9]+) queue=(-1|[0-9]+) transfer=(-1|[0-9]+) staged=[0-9]+ copies=[0-9]+' > "$D/$2.copy"
      fi
      [ -z "$why" ] || stop "$why，请执行 end 还原"
      if { [ "$REV" = v2.3.8 ] || { [ "$REV" = v2.3.9 ] || recent_slabs; }; } && [ -r "$HERE/cc_push.awk" ]; then
        awk -f "$HERE/cc_push.awk" "$F/ikernel.log" > "$D/$2.push" || echo unavailable > "$D/$2.push"
        [ -s "$D/$2.push" ] || echo unavailable > "$D/$2.push"
      fi
      n=$(awk -v a="$A" -v b="$E" 'BEGIN {print int(b-a)}')
    fi
    front
    if [ "$REV" != v2.2.6 ]; then
      tail -n +$((g + 1)) $F/gpu-host.log | grep -a 'frames to the app in' > $D/$2.window
    fi
    [ -n "$why" ] || sleep 11
    if { [ "$REV" = v2.3.9 ] || recent_slabs; } && [ "$auto" = 1 ] && [ "$2" = innercc ] && [ "${4:-}" = short ] && [ -z "$why" ]; then
      # Existing 250 ms touch trace. A missing lift here is not a missing HID up.
      grep -aoE '^touch: down (at rest|on a moving picture), -?[0-9]+ ms after the last lift; first move [+]-?[0-9]+, lifted [+]-?[0-9]+;' "$F/ikernel.log" > "$D/$2.motion" || :
      [ "$(wc -l < "$D/$2.motion")" = 6 ] || echo unavailable > "$D/$2.motion"
      : > "$D/$2.segments"
      if ! awk -v segments="$D/$2.segments" -f "$HERE/cc_window.awk" "$F/ikernel.log" > "$D/$2.active"; then
        echo unavailable > "$D/$2.active"
        echo unavailable > "$D/$2.segments"
      fi
      : > "$D/$2.pad"
      if allocation_events; then
        if [ -r "$HERE/cc_pending.awk" ]; then
          awk -f "$HERE/cc_pending.awk" "$F/gpu-host.log" > "$D/$2.pending" || echo unavailable > "$D/$2.pending"
        fi
        grep -aE '^m2v-alloc [0-9]+ [0-9]+ [0-9]+ [0-9]+ [012]$' "$F/gpu-host.log" > "$D/$2.alloc" || :
      fi
      need_exact=0
      ! recent_slabs || need_exact=1
      if ! cc_bracket "$D/$2.path" "$F/gpu-host.log" "$D/$2.pad" |
        awk -v require_pace=1 -v require_exact="$need_exact" -f "$HERE/cc_slabs.awk" > "$D/$2.bracket" || [ ! -s "$D/$2.pad" ]; then
        echo unavailable > "$D/$2.bracket"
      fi
    fi
    tail -n +$((k + 1)) $F/ikernel.log | grep -aE 'planes: |frames: ' > $D/$2.planes; tail -n +$((g + 1)) $F/gpu-host.log | grep -aE 'gpu work|the display:|plane stages:|plane detail:|planes: GL (retry|reset)|planes: output allocation failed' > $D/$2.gpu
    if [ "$auto" = 1 ] && [ "$2" = innercc ] && [ "${4:-}" = short ] && recent_slabs; then
      awk 'BEGIN {ok=0} /^offset=/ {for(i=1;i<=NF;i++) if ($i ~ /^max_ms=[0-9]+$/) {
        split($i,a,"="); ok=(a[2]+0<3000)
      }} END {exit !ok}' "$D/$2.active" || stop "活动帧延迟达到3秒或记录不全，先 end"
    fi
    if [ "$watching" = 1 ] && grep -aqE 'planes: (GL retry|GL reset|output allocation failed|delivery stalled)' "$D/$2.gpu" "$D/$2.planes"; then invalid=1; fi
    { echo "== $2（$(cat $D/mode 2>/dev/null)）$n 秒$why，电池 $b → $t，电池端绝对功率均值 $(awk '{ t += $1; if ($1=="NA") bad=1 } END { if (!NR || bad) print "NA"; else printf "%.2f", t / NR }' $D/$2.power) W"
      if [ "$invalid" = 1 ]; then echo "本组无效：显卡重建、分配失败或持续未交付，停止四层转并执行 end"; fi
      if [ "$REV" != v2.2.6 ] || [ "$(cat $D/mode 2>/dev/null)" = plain ]; then frames $D/$2.planes "$2"; fi
      if [ "$REV" != v2.2.6 ]; then
        awk '/frames to the app in/ {
          for (i=2;i<=NF;i++) {
            if ($i=="frames") sent+=$(i-1)
            if ($i=="released,") rel+=$(i-1)
            if ($i=="dropped,") drop+=$(i-1)
            if ($i=="waits") waits+=$(i-1)
          }
          n++
        } END { if (n) printf "显卡窗口内报告 %d 次，送交 %d，释放 %d，丢弃 %d，等释放 %d 次\n", n,sent,rel,drop,waits; else print "没有显卡交付统计" }' $D/$2.window
      fi
      if [ "$(cat $D/mode 2>/dev/null)" != plain ]; then sums $D/$2.planes $A $E; fi; } | tee -a $D/seen.txt
    [ "$invalid" = 0 ] && [ -z "$why" ] || stop "停止本组，请执行 end 还原";;
  end) [ -e $K/args.ok ] || [ -s $D/holds.txt ] || [ -s $D/seen.txt ] || [ -s $D/events.txt ] || { rmdir $D 2>/dev/null; rm -f $K/run; stop "没有要还原的，也没有新结果；上一次的结果包没有动"; }
    ok=1; keep; w=; [ -e $K/args.ok ] && w=1; args_back || ok=
    cp $F/session.log $D/ 2>/dev/null; cp $T/idroid-boost.log $D/boostd.log 2>/dev/null
    [ -n "$w" ] && [ -n "$ok" ] && { quiet am force-stop $P; sleep 10; quiet am start -n $P/.MainActivity; }
    for x in groups opened holds seen events; do cat $D/$x.txt 2>/dev/null; done > $D/check.txt
    rm -f $OUT; tar -czf $OUT -C $T --exclude='*.png' $RUN 2>/dev/null; cat $D/check.txt
    [ -s $OUT ] && echo "打包好了（不含截图）：$OUT；截图在 $D" || echo "【注意】没打包成功，原始文件在 $D"
    [ -n "$ok" ] || stop "没有还原干净，备份还在 $K。再运行一次 end；还不行就原样发回，不要自己改"
    rm -f $K/run $K/args.new $K/began; echo "已还原。";;
  *) sed -n 4,12p "$HERE/v226.sh";;
esac
