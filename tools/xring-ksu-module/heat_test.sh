#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 某个软件用起来时，电花在哪：整机功率和温度、各处理器和显卡的频率、每个线程用掉的处理器时间。
#   sh heat_test.sh still 目录 编号 秒数   期间不碰屏幕（看视频、停着不动）
#   sh heat_test.sh feed  目录 编号 秒数   每 3 秒自动往上滑一次（小红书这类一直往下看的）
#   sh heat_test.sh list  目录 编号 秒数   每 3 秒自动滑一次，4 次往上 4 次往下（聊天列表、设置）
#   sh heat_test.sh watch 目录 编号 秒数   每 40 秒自动滑到下一个视频（小红书全屏看视频）
#   sh heat_test.sh play  目录 编号 秒数   由人正常操作（游戏），脚本自己不滑
#   sh heat_test.sh cool                    等电池凉到 33 度以下，最多 8 分钟
# 只读，不改设置。不截图，不记任何文字内容。
W=$1; D=$2; G=$3; T=$4; P=dev.idroid.panel; F=/data/data/$P/files/duo; B=/sys/class/power_supply/battery
v() { x=0; read -r x 2>/dev/null < "$1"; echo "${x:-0}"; }
if [ "$W" = cool ]; then
  n=0; while [ "$(v $B/temp)" -gt 330 ] && [ $n -lt 48 ]; do sleep 10; n=$((n + 1)); done
  echo "电池 $(v $B/temp)（十分之一度），等了 $((n * 10)) 秒"; exit 0
fi
[ -n "$T" ] && [ -d "$D" ] || { echo '用法: sh heat_test.sh still|feed|list|watch|play 目录 编号 秒数'; exit 1; }
[ -e "$D/$G.power" ] && { echo "编号 $G 已经用过，换一个"; exit 1; }
pidof libgpuhost.so > /dev/null || { echo "没有找到 iDroid，请先打开"; exit 1; }
set -- $(dumpsys window displays 2>/dev/null | grep -m1 -o 'cur=[0-9]*x[0-9]*' | tr -c '0-9\n' ' ')
[ "${1:-0}" -gt 0 ] && [ "${2:-0}" -gt 0 ] || { echo "读不到屏幕大小"; exit 1; }
X=$(($1 / 2)); LOW=$(($2 * 70 / 100)); HIGH=$(($2 * 35 / 100))
threads() { grep -s '' /proc/[0-9]*/task/[0-9]*/stat; }
states() { for p in /sys/devices/system/cpu/cpufreq/policy*; do sed "s/^/${p##*/} /" "$p/stats/time_in_state" 2>/dev/null; done; }
zone() { for z in /sys/class/thermal/thermal_zone*; do [ "$(cat $z/type 2>/dev/null)" = "$1" ] && echo "$z/temp" && return; done; }
C=$(zone cpu-8-1); U=$(zone gpu-ss-1); RUN=""
stop() { [ -n "$RUN" ] && kill "$RUN" 2>/dev/null; RUN=""; }
trap 'stop; exit 1' INT TERM HUP
swipes() {
  i=0
  while :; do
    [ "$W" = watch ] && { sleep 38; input swipe $X $LOW $X $(($LOW / 4)) 150 </dev/null >/dev/null 2>&1; continue; }
    a=$LOW; b=$HIGH; [ "$W" = list ] && [ $((i % 8)) -ge 4 ] && a=$HIGH && b=$LOW
    input swipe $X $a $X $b 200 </dev/null >/dev/null 2>&1; i=$((i + 1)); sleep 2.8
  done
}
if [ "$W" = play ]; then echo "开始 $G，$T 秒，请正常操作，结束前不要停"; else echo "开始 $G，$T 秒，不要碰屏幕"; fi
from=$(wc -l < "$F/gpu-host.log"); kfrom=$(wc -l < "$F/ikernel.log"); since=$(date '+%m-%d %H:%M:%S.000')
threads > "$D/$G.t0"; states > "$D/$G.s0"; cut -d' ' -f1 /proc/uptime > "$D/$G.time"
[ "$W" = still ] || [ "$W" = play ] || { swipes & RUN=$!; }
echo "up mA mV bat cpu gpu gpufreq p0 p4 p8 load avail_kb" > "$D/$G.power"
began=$(cut -d. -f1 /proc/uptime); end=$((began + T))
while :; do
  read -r up x < /proc/uptime; [ "${up%.*}" -ge $end ] && break
  [ "$(v $B/temp)" -ge 470 ] && { echo "【太烫】电池到 47 度，提前停止录制" >&2; T=$((${up%.*} - began + 1)); break; }
  read -r l x < /proc/loadavg
  echo "$up $(v $B/current_now) $(v $B/voltage_now) $(v $B/temp) $(v "$C") $(v "$U") $(v /sys/class/devfreq/gpufreq_core/cur_freq) $(v /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq) $(v /sys/devices/system/cpu/cpufreq/policy4/scaling_cur_freq) $(v /sys/devices/system/cpu/cpufreq/policy8/scaling_cur_freq) $l $(sed -n 's/^MemAvailable: *\([0-9]*\).*/\1/p' /proc/meminfo)"
  sleep 1
done >> "$D/$G.power"
cut -d' ' -f1 /proc/uptime >> "$D/$G.time"; threads > "$D/$G.t1"; states > "$D/$G.s1"
# 日志只取录功率的这一段，不含下面的第二段
to=$(wc -l < "$F/gpu-host.log"); sed -n "$((kfrom + 1)),\$p" "$F/ikernel.log" | grep -aE 'transactions to the compositor|swap rhythm' > "$D/$G.kernel"
# 第二段（PERF 秒，默认 10）：这些时间花在哪段代码
simpleperf record -a -e cpu-clock -f 400 -g --duration "${PERF:-10}" -o "$D/$G.perf" > /dev/null 2>&1
stop
[ -s "$D/$G.perf" ] && { simpleperf report -i "$D/$G.perf" --sort comm,dso --percent-limit 0.3 > "$D/$G.code" 2>&1; gzip -f "$D/$G.perf"; }
sed -n "$((from + 1)),${to}p" "$F/gpu-host.log" | grep -aE 'gpu work|m2v-share|the display:|frame hint|passes over' > "$D/$G.gpu"
logcat -d -s iDroidVideo:V -T "$since" 2>/dev/null | tail -n 200 > "$D/$G.video"
grep -a 'Android .* decoder' "$F/ikernel.log" | tail -n 4 >> "$D/$G.video"
# 每个线程、每个进程用了多少处理器（100 = 占满一个核）
awk -v secs="$T" '
  { s = $0; i = index(s, ":"); split(substr(s, 1, i), q, "/"); r = substr(s, i + 1)
    a = index(r, "("); n = 0; for (k = length(r); k > 0; k--) if (substr(r, k, 1) == ")") { n = k; break }
    name = substr(r, a + 1, n - a - 1); split(substr(r, n + 2), f, " "); key = q[3] "/" q[5]; t = f[12] + f[13]
    if (FILENAME == ARGV[1]) { old[key] = t; next }
    if (q[3] == q[5]) main[q[3]] = name
    d = t - old[key]; if (d > 0) { th[key] = d; nm[key] = name; pr[q[3]] += d; all += d } }
  END { printf "0 合计 %.0f\n", all / secs
    for (p in pr) printf "1 %.1f %s %s\n", pr[p] / secs, p, main[p]
    for (k in th) { split(k, z, "/"); printf "2 %.1f %s %s : %s\n", th[k] / secs, k, main[z[1]], nm[k] } }' \
  "$D/$G.t0" "$D/$G.t1" | sort -k1,1n -k2,2rn | awk '$1 == 0 || ++n[$1] <= 40' > "$D/$G.cpu"
rm -f "$D/$G.t0" "$D/$G.t1"
awk 'NR == FNR { o[$1 " " $2] = $3; next } { d = $3 - o[$1 " " $2]; if (d > 0) print $1, $2 / 1000, d / 100 }' "$D/$G.s0" "$D/$G.s1" > "$D/$G.freq"
rm -f "$D/$G.s0" "$D/$G.s1"
awk 'NR > 1 { m = $2 < 0 ? -$2 : $2; if (m > 20000) m /= 1000; u = $3 > 100000 ? $3 / 1000 : $3; w += m * u / 1e6; n++; if (n == 1) b = $4; e = $4; g += $7 }
  END { if (n) printf "%d 次采样，平均 %.1f W，电池 %.1f -> %.1f 度，显卡平均 %.0f MHz\n", n, w / n, b / 10, e / 10, g / n / 1e6 }' "$D/$G.power" | tee "$D/$G.sum"
sed -n '1,7p' "$D/$G.cpu"
echo "已结束 $G"
