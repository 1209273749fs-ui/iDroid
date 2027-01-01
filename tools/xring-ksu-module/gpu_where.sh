#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 显卡的时间和内存读写花在哪，安卓每一张画面是什么时候真正上屏的（root，只读，不改任何设置）。
#   sh gpu_where.sh            全自动，约 1 分钟：桌面不动、拉控制中心、左右翻桌面，各录一段
#   sh gpu_where.sh 名字 秒数   录现在屏幕上的画面（打游戏、看视频时用），不碰屏幕。例：sh gpu_where.sh 音游 15
# 计数是整块显卡的，安卓自己画的也算在内，只拿同一个场景的两次来比。录的时候耗电会偏高，不要拿来比功耗。
# 每次都用新目录，不会混进上次的数据。中途断开、按停，都会把自己开的录制关掉。
P=dev.idroid.panel; T=/data/local/tmp; OUT=/sdcard/Download/gpu_where_result.tar.gz
ID=$(date +%m%d_%H%M%S)_$$; TR=/data/misc/perfetto-traces/idroid-where-$ID.pftrace; D=$T/gpu_where_$ID
[ "$(id -u)" = 0 ] || { echo "要用 root：su -mm -c 'sh $0'"; exit 1; }
p=; c=; BAD=
# 只停这个脚本自己开的两个程序
clean() { trap - EXIT HUP INT TERM; for x in $p $c; do kill $x 2>/dev/null; done; rm -f "$TR"; rm -rf "$D"; }
trap clean EXIT; trap 'echo "【停】被中断了，已清理"; exit 1' HUP INT TERM
stop() { echo "【停】$*"; exit 1; }
quiet() { "$@" </dev/null >/dev/null 2>&1; }
front() { dumpsys window 2>/dev/null | grep mCurrentFocus | grep -q "$P/"; }
size() { dumpsys window displays 2>/dev/null | sed -n '/mDisplayId=0 /,$p' | grep -m1 -o 'cur=[0-9]*x[0-9]*'; }
A=$(pm path $P </dev/null 2>/dev/null | head -1); A=${A#package:}; C=${A%/*}/lib/arm64/libidroidgpucounters.so
[ -x "$C" ] || stop "这个版本的 iDroid 里没有计数工具，要 v2.2.5 之后的版本"
front || stop "iDroid 不在屏幕最前面"
NAME=$1; SECS=${2:-12}
case "$SECS" in ''|*[!0-9]*) stop "秒数要写数字";; esac
[ "$SECS" -ge 3 ] && [ "$SECS" -le 60 ] || stop "秒数要在 3 到 60 之间"
case "$NAME" in */*|.*|-*) stop "名字里不能有 / ，也不能用点或横线开头";; esac
mkdir "$D" || stop "建不了目录"
# 先试两秒：驱动不给数就直说，不往下录。卡住也不会一直等：计数工具到点会自己退出，外面再加一道时限
timeout -s KILL 20 "$C" 2 200 > "$D/try.txt" 2>&1 || { cat "$D/try.txt"; stop "这台手机的驱动不给计数，上面是原因。把它记下来就行，不用再试"; }
SIZE=$(size); set -- $(echo "$SIZE" | tr -c '0-9\n' ' '); W=${1:-0}; H=${2:-0}
# 每划一下之前都再看一眼：iDroid 还在最前面、屏幕大小没变，才划；否则整个停下
swipe() {
  front && [ "$(size)" = "$SIZE" ] || { : > "$D/lost"; return 1; }
  quiet input swipe "$@"
}
home() { swipe $((W / 2)) $((H - 4)) $((W / 2)) $((H / 2)) 180; }
rec() { # 名字 秒数 做什么
  why=
  perfetto --txt -c - -o "$TR" > "$D/$1.perfetto.txt" 2>&1 <<EOT &
buffers { size_kb: 32768 fill_policy: DISCARD }
duration_ms: $(($2 * 1000 + 500))
data_sources { config { name: "android.surfaceflinger.frametimeline" } }
data_sources { config { name: "linux.ftrace" ftrace_config {
  ftrace_events: "power/gpu_frequency"
  ftrace_events: "power/gpu_work_period"
} } }
EOT
  p=$!; timeout -s TERM $(($2 + 15)) "$C" $2 50 > "$D/$1.counters.txt" 2>&1 & c=$!
  sleep 0.5; $3
  [ -e "$D/lost" ] && stop "iDroid 不在最前面了，或者屏幕大小变了，已停下，没有再划"
  wait $c; r=$?; c=
  case $r in 0) ;; 3) why="计数不完整，不能拿来比";; *) why="计数失败（$r）";; esac
  wait $p; r=$?; p=
  [ $r = 0 ] && [ -s "$TR" ] || why="$why 安卓画面时间没录到（$r）"
  [ -s "$TR" ] && gzip -c "$TR" > "$D/$1.pftrace.gz"; rm -f "$TR"
  front && [ "$(size)" = "$SIZE" ] || why="$why 录完时 iDroid 已不在最前面或屏幕大小变了"
  echo "== $1 ${why:+【这组不算】$why}"; [ -z "$why" ] || { BAD="$BAD $1"; echo "$1：$why" >> "$D/失败.txt"; }
  grep '^#' "$D/$1.counters.txt" | grep -E '%|RAM|pixels:|render_passes|not given|not read|samples|INCOMPLETE'
}
pulls() { i=0; while [ $i -lt 3 ]; do swipe $((W * 95 / 100)) 2 $((W * 95 / 100)) $((H * 65 / 100)) 450 || return; sleep 1; home || return; sleep 1; i=$((i + 1)); done; }
pages() { i=0; while [ $i -lt 4 ]; do swipe $((W * 75 / 100)) $((H / 2)) $((W * 25 / 100)) $((H / 2)) 200 || return; sleep 1; swipe $((W * 25 / 100)) $((H / 2)) $((W * 75 / 100)) $((H / 2)) 200 || return; sleep 1; i=$((i + 1)); done; }
if [ -n "$NAME" ]; then rec "$NAME" "$SECS" true
else
  [ $W -ge 1500 ] && [ $H -ge 1500 ] || stop "要展开手机"
  home || stop "iDroid 不在最前面了"; sleep 2
  echo "请不要碰屏幕，约 1 分钟"
  rec 桌面不动 8 true; rec 控制中心 10 pulls; rec 翻桌面 12 pages
fi
tar -czf "$OUT" -C $T "gpu_where_$ID" || stop "打包失败"
if [ -n "$BAD" ]; then echo "录完了，但这几组不算：$BAD。结果在 $OUT"; exit 2; fi
echo "完成，结果在 $OUT"
