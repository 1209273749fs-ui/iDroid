#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 控制中心拉下来时，有一张画面会卡 40～90 毫秒。这个脚本录下那一刻：卡在哪一步、谁在忙（root）。
#   sh cc_stage.sh        全自动，约 5 分钟：换参数重开、录两段、还原、重开、打包
#   sh cc_stage.sh back   中途断了，只还原
# 展开手机、iDroid 已装好即可。显卡服务自己的逐步计时打开后会多写日志，只在这几分钟里开。
HERE=$(cd "$(dirname "$0")" && pwd); cd "$HERE" || exit 1
P=dev.idroid.panel; F=/data/data/$P/files/duo; T=/data/local/tmp; K=$T/cc_stage.keep; OUT=/sdcard/Download/cc_stage_result.tar.gz
TR=/data/misc/perfetto-traces/idroid-cc.pftrace
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $HERE/cc_stage.sh'"; exit 1; }
quiet() { "$@" </dev/null >/dev/null 2>&1; }
stop() { echo "【停】$*"; exit 1; }
FILES="ikernel.args gpu-host.args"
# 先备份、核对一致，才改；还原、核对一致，才删备份。
back() {
  [ -e $K/ok ] || return 0
  for x in $FILES; do
    if [ -e $K/$x.none ]; then rm -f $F/$x; [ ! -e $F/$x ] || return 1
    else cat $K/$x > $F/$x; cmp -s $K/$x $F/$x || return 1; fi
  done
  rm -f $K/ok; rm -rf $K
}
leave() { trap - EXIT; quiet am force-stop $P; sleep 10; back && { echo "已还原。"; quiet am start -n $P/.MainActivity; } || echo "【停】没有还原干净，备份在 $K。运行 sh cc_stage.sh back"; }
[ "$1" = back ] && { leave; exit; }
[ -z "$1" ] || stop "不认识 $1"
[ -e $T/v2.2.5.keep/args.ok ] && stop "v225.sh 还没还原，先运行它的 end"
[ -e $K/ok ] && stop "上一次没还原，先运行 sh cc_stage.sh back"
[ -d $F ] || stop "没找到 iDroid 的数据"
t=$(cat /sys/class/power_supply/battery/temp 2>/dev/null); [ "${t:-0}" -lt 420 ] || stop "电池 $t（42 度以上），放凉再测"
D=$T/cc_stage-$(date +%m%d-%H%M%S); rm -rf $K; mkdir -p $K $D || stop "建不了目录"
for x in $FILES; do
  if [ -e $F/$x ]; then cp $F/$x $K/$x && cmp -s $F/$x $K/$x || stop "备份 $x 失败，什么都没改"
  else : > $K/$x.none; [ -e $K/$x.none ] || stop "写不了备份，什么都没改"; fi
done
sync; : > $K/ok; [ -e $K/ok ] || stop "写不了备份，什么都没改"
trap leave EXIT; trap 'exit 1' TERM INT HUP
quiet am force-stop $P; sleep 10
put() { # 文件 一行一个参数…
  f=$1; shift; { cat $K/$f 2>/dev/null; echo; for x in "$@"; do echo "$x"; done; } > $K/new
  cat $K/new > $F/$f; cmp -s $K/new $F/$f || stop "$f 没写进去"
  chown "$(stat -c %u:%g $F)" $F/$f; chmod 600 $F/$f; chcon --reference=$F $F/$f 2>/dev/null
}
grep -q -e '^--log$' $K/ikernel.args 2>/dev/null || put ikernel.args --log frames
put gpu-host.args --env REIMS_VGPU_LOG=warn,reims_vgpu::trip=debug
: > $K/began; quiet am start -n $P/.MainActivity
n=0; while [ ! $F/root/private/var/idroid/home-ready -nt $K/began ]; do [ $n -lt 180 ] || stop "3 分钟了 iOS 桌面还没出来"; sleep 1; n=$((n + 1)); done
sleep 40
grep -aq 'trip at ' $F/gpu-host.log || stop "逐步计时没打开，不用往下测"
dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || stop "iDroid 不在屏幕最前面"
set -- $(dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' '); W=${1:-0}; H=${2:-0}
[ $W -ge 1500 ] && [ $H -ge 1500 ] || stop "要展开手机"
mark() { echo "$1 $(date +%s.%N) $(cut -d' ' -f1 /proc/uptime)" >> $D/marks.txt; }
# 控制中心 5 次，再拉通知中心 2 次作对照。每次记下是几点几分几毫秒。
pulls() {
  j=1; while [ $j -le 7 ]; do
    x=$((W * 95 / 100)); n=cc; [ $j -gt 5 ] && { x=$((W * 20 / 100)); n=nc; }
    mark $1-$n$j; quiet input swipe $x 2 $x $((H * 65 / 100)) 450; sleep 1
    [ $1 = look ] && screencap -p $D/$n$j.png; sleep 0.3
    quiet input swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H * 50 / 100)) 180; sleep 1.2; j=$((j + 1))
  done
}
echo "第 1 段：谁在跑、谁在等"
perfetto --txt -c - -o $TR > $D/perfetto.txt 2>&1 <<EOF &
buffers { size_kb: 131072 fill_policy: DISCARD }
duration_ms: 30000
data_sources { config { name: "linux.ftrace" ftrace_config {
  ftrace_events: "sched/sched_switch"
  ftrace_events: "sched/sched_waking"
  ftrace_events: "power/cpu_frequency"
  ftrace_events: "power/gpu_frequency"
  ftrace_events: "power/gpu_work_period"
  compact_sched { enabled: true }
} } }
data_sources { config { name: "linux.process_stats"
  process_stats_config { scan_all_processes_on_start: true } } }
EOF
c=$!; sleep 2; pulls trace; wait $c
[ -s $TR ] && { gzip -c $TR > $D/cc.pftrace.gz; rm -f $TR; } || echo "第 1 段没录到，原因在 perfetto.txt"
sleep 3; echo "第 2 段：忙的是哪段程序"
simpleperf record -a -e cpu-clock -f 1000 --call-graph fp --duration 28 -o $D/cc.perf > $D/simpleperf.txt 2>&1 & c=$!
sleep 2; pulls perf; wait $c; [ -s $D/cc.perf ] && gzip -f $D/cc.perf || echo "第 2 段没录到，原因在 simpleperf.txt"
echo "第 3 段：不录任何东西，只留计时和截图"; pulls look; sleep 2
grep -aE 'frames: |touch: |come late|late frames' $F/ikernel.log > $D/frames.log
grep -aE 'trip at |rt metrics at |card at ' $F/gpu-host.log > $D/trip.log
rm -f $OUT; tar -czf $OUT -C $T --exclude='*.png' ${D#$T/}; leave
echo "拉了 $(grep -c . $D/marks.txt) 次，触摸 $(grep -c 'touch: ' $D/frames.log) 条，计时 $(grep -c 'card at' $D/trip.log) 条"
[ -s $OUT ] && echo "打包好了（不含截图）：$OUT；截图在 $D" || echo "【注意】没打包成功，原始文件在 $D"
