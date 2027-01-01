#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 显卡的时间和内存读写花在哪，安卓每一张画面是什么时候真正上屏的（root，只读，不改任何设置）。
#   sh gpu_where.sh            全自动，约 1 分钟：桌面不动、拉控制中心、左右翻桌面，各录一段
#   sh gpu_where.sh 名字 秒数   录现在屏幕上的画面（打游戏、看视频时用），不碰屏幕。例：sh gpu_where.sh 音游 15
# 计数是整块显卡的，安卓自己画的也算在内，只拿同一个场景的两次来比。录的时候耗电会偏高，不要拿来比功耗。
P=dev.idroid.panel; T=/data/local/tmp; TR=/data/misc/perfetto-traces/idroid-where.pftrace; OUT=/sdcard/Download/gpu_where_result.tar.gz
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $0'"; exit 1; }
stop() { echo "【停】$*"; exit 1; }
quiet() { "$@" </dev/null >/dev/null 2>&1; }
A=$(pm path $P </dev/null 2>/dev/null | head -1); A=${A#package:}; C=${A%/*}/lib/arm64/libidroidgpucounters.so
[ -x "$C" ] || stop "这个版本的 iDroid 里没有计数工具，要 v2.2.5 之后的版本"
dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/" || stop "iDroid 不在屏幕最前面"
NAME=$1; SECS=${2:-12}
case "$SECS" in ''|*[!0-9]*) stop "秒数要写数字";; esac
[ "$SECS" -ge 3 ] && [ "$SECS" -le 60 ] || stop "秒数要在 3 到 60 之间"
case "$NAME" in */*|.*) stop "名字里不能有 / ，也不能用点开头";; esac
D=$T/gpu_where; mkdir -p $D || stop "建不了目录"
# 先试一秒：驱动不给数就直说，不往下录
"$C" 1 200 > $D/try.txt 2>&1 || { cat $D/try.txt; stop "这台手机的驱动不给计数，上面是原因。把它记下来就行，不用再试"; }
W=0; H=0; set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' '); W=${1:-0}; H=${2:-0}
rec() { # 名字 秒数 做什么
  perfetto --txt -c - -o $TR > "$D/$1.perfetto.txt" 2>&1 <<EOT &
buffers { size_kb: 32768 fill_policy: DISCARD }
duration_ms: $(($2 * 1000 + 500))
data_sources { config { name: "android.surfaceflinger.frametimeline" } }
data_sources { config { name: "linux.ftrace" ftrace_config {
  ftrace_events: "power/gpu_frequency"
  ftrace_events: "power/gpu_work_period"
} } }
EOT
  p=$!; "$C" $2 50 > "$D/$1.counters.txt" 2>&1 & c=$!
  sleep 0.5; $3; wait $c; wait $p
  [ -s $TR ] && gzip -c $TR > "$D/$1.pftrace.gz"; rm -f $TR
  echo "== $1"; grep '^#' "$D/$1.counters.txt" | grep -E '%|RAM|pixels|render_passes|not given|samples'
}
pulls() { i=0; while [ $i -lt 3 ]; do quiet input swipe $((W * 95 / 100)) 2 $((W * 95 / 100)) $((H * 65 / 100)) 450; sleep 1; quiet input swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H / 2)) 180; sleep 1; i=$((i + 1)); done; }
pages() { i=0; while [ $i -lt 4 ]; do quiet input swipe $((W * 75 / 100)) $((H / 2)) $((W * 25 / 100)) $((H / 2)) 200; sleep 1; quiet input swipe $((W * 25 / 100)) $((H / 2)) $((W * 75 / 100)) $((H / 2)) 200; sleep 1; i=$((i + 1)); done; }
if [ -n "$NAME" ]; then rec "$NAME" "$SECS" true
else
  [ $W -ge 1500 ] && [ $H -ge 1500 ] || stop "要展开手机"
  quiet input swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H / 2)) 180; sleep 2
  echo "请不要碰屏幕，约 1 分钟"
  rec 桌面不动 8 true; rec 控制中心 10 pulls; rec 翻桌面 12 pages
fi
tar -czf $OUT -C $T gpu_where && echo "完成，结果在 $OUT"
