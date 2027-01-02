#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Run only on an already verified idle Duo desktop, with the installed APK digest.
# Three Home/resume pairs; no screen content, event IDs or raw logs.
cd "$(dirname "$0")" || exit 1
[ -r cc_guard.sh ] && [ -r cc_push.awk ] || exit 1
[ "$(getprop ro.product.device)" = lhasa ] && [ "$(id -u)" = 0 ] || exit 1
case "${1:-}" in ''|*[!0-9a-f]*) exit 1;; esac
[ "${#1}" = 64 ] || exit 1
apk=$(pm path dev.idroid.panel | head -1)
[ "$(sha256sum "${apk#package:}" | cut -c1-64)" = "$1" ] || exit 1
for file in /data/local/tmp/*.keep/args.ok;do [ ! -e "$file" ] || exit 1;done
. ./cc_guard.sh
F=/data/data/dev.idroid.panel/files/duo
d=/sys/fs/cgroup/apps/uid_$(stat -c %u /data/data/dev.idroid.panel)
old=$(pidof dev.idroid.panel)
start=$(stat -c %Y "$F/root/private/var/idroid/home-ready")
case "$old:$start" in *[!0-9:]*|:*|*:) exit 1;; esac
[ -n "$old" ] && [ -n "$start" ] && [ ! -e "$F/gpu-host.args" ] || exit 1
[ "$(grep -ac 'push service started' "$F/ikernel.log")" = 1 ] || exit 1
front(){ am start -n dev.idroid.panel/.MainActivity >/dev/null 2>&1; }
check(){
 t=$(cat /sys/class/power_supply/battery/temp)
 free=$(awk '/^MemFree:/{print $2}' /proc/meminfo)
 psi=$(awk '/^full /{split($2,a,"=");print int(a[2])}' /proc/pressure/memory)
 low=$(cat "$d/ios/memory.low" "$d/memory.low" /sys/fs/cgroup/apps/memory.low|xargs)
 echo "$low" | awk 'NF==3 && $1~/^[0-9]+$/ && $2~/^[0-9]+$/ && $3~/^[0-9]+$/ {ok=1} END{exit !ok}' || exit 6
 top=$(dumpsys -t 2 activity activities|grep -c 'topResumedActivity.*dev[.]idroid[.]panel/')
 echo "$round $phase $i $top $t $free $psi $low $(cut -d' ' -f1 /proc/uptime) $(cat /sys/class/power_supply/battery/current_now) $(cat /sys/class/power_supply/battery/voltage_now) $(awk '/^MemAvailable:/{print $2}' /proc/meminfo)"
 cc_check "$t" "$free" "$psi" 1 || exit 7
 [ "$top" = "$phase" ] && [ "$old" = "$(pidof dev.idroid.panel)" ] && [ "$(stat -c %Y "$F/root/private/var/idroid/home-ready")" = "$start" ] && [ "$(grep -ac 'push service started' "$F/ikernel.log")" = 1 ] || exit 8
 if grep -aqE "planes: (GL retry|GL reset|output allocation failed|delivery stalled)" "$F/gpu-host.log"; then exit 11;fi
}
cc_sample || exit 1
appuid=$(stat -c %u /data/data/dev.idroid.panel)
snapshot(){
  echo "point $round $phase $(cut -d' ' -f1 /proc/uptime) $(cc_marker "$appuid")"
  awk -F '\t' -v p="app $old" '$2==p && $3=="shown" && $4~/^[0-9]+ ms after coming to the front$/ {n++;prev=last;last=$4+0}END{print "shown",n+0,prev+0,last+0}' "$F/session.log"
  awk '/^gpu-host: the display: [0-9]+ frames to the app in /{frames+=$4;drops+=$17;waits+=$19} /^gpu-host: the display: no copy of surface /{pending++} END{print "gpu",frames+0,drops+0,waits+0,pending+0}' "$F/gpu-host.log"
}
last_shown(){
  awk -F '\t' -v p="app $old" '$2==p && $3=="shown" && $4~/^[0-9]+ ms after coming to the front$/ {key=$1}END{print key}' "$F/session.log"
}
lock=/data/local/tmp/cc235.lock
mkdir "$lock" || exit 1
finish(){
 rc=$?
 trap - EXIT HUP INT TERM
 if [ "$rc" != 0 ];then
   echo "resume-STOP code=$rc reason=${cc_reason:-check}"
   front || rc=15
 fi
 rmdir "$lock" || rc=14
 exit "$rc"
}
trap finish EXIT
trap 'exit 12' HUP INT TERM
round=0;phase=1;i=0;check;snapshot
for round in 1 2 3;do
 phase=0; input keyevent KEYCODE_HOME || exit 2
 for i in $(seq 1 10);do sleep 0.85;check;done
 [ "$low" = '0 0 0' ] || exit 9
 snapshot
 before=$(last_shown)
 phase=1;front || exit 3
 for i in $(seq 1 15);do
   sleep 0.9;check
   if [ "$i" = 3 ];then
     after=$(last_shown)
     [ -n "$after" ] && [ "$after" != "$before" ] || exit 13
   fi
 done
 echo "$low"|awk 'NF==3&&$1>0&&$1==$2&&$1==$3{ok=1}END{exit !ok}' || exit 10
 snapshot
 awk -f cc_push.awk "$F/ikernel.log"|tail -1
done
echo cycles-PASS
