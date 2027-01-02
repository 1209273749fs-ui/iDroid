#!/system/bin/sh
# One bounded run. No boot hook, no wake lock, no network or UI input.
set -eu
umask 077
cd /data/adb/tm-field || exit 1
[ "$(id -u)" = 0 ] && [ "$(getprop ro.product.device)" = lhasa ] || exit 1
mkdir running || exit 1
trap 'rm -f pid; rmdir running' EXIT
[ ! -e stop ] || exit 1
userstop=/data/data/dev.tianmen.duo.lab/no_backup/stop-field
app=/data/data/dev.idroid.panel
duo=$app/files/duo
cg=/sys/fs/cgroup/apps/uid_$(stat -c %u "$app")
bat=/sys/class/power_supply/battery
read -r up rest </proc/uptime
deadline=$((${up%.*}+50400))
file=field-$(date +%s).csv
[ ! -e "$file" ] || exit 1
printf '%s\n' "$$" >pid
printf '%s\n' "$file" >current
echo 'epoch,uptime,panel_pid,adj,lab_pid,temp_dC,percent,current_uA,voltage_uV,charge_uAh,charging,free_kb,available_kb,psi_full,ios_bytes,swap_bytes,cpu_us,low_ios,low_app,low_apps,frames,drops,waits,hint_windows,worst_ms,windows_over33,apsd_start,transport,gl_fault,partial' >"$file"
gpos=-1; kpos=-1; gi=0; ki=0
# Read new bytes (a split line can be missed), bounded to the latest 128 KiB per source.
advance() {
  path=$1; old=$2; inode=$3
  pos=-1; ino=0; start=0; partial=0
  [ -f "$path" ] && [ ! -L "$path" ] || return 0
  set -- $(stat -c '%i %s' "$path" 2>/dev/null || echo '0 0')
  ino=$1; pos=$2
  if [ "$old" -lt 0 ]; then start=$pos
  elif [ "$inode" != "$ino" ] || [ "$old" -gt "$pos" ]; then partial=1
  else start=$old; fi
  if [ $((pos-start)) -gt 131072 ]; then start=$((pos-131072)); partial=1; fi
}
slice() {
  if [ "$2" -gt "$3" ]; then
    tail -c +$(($3+1)) "$1" 2>/dev/null | head -c $(($2-$3))
  fi
}
for i in $(seq 1 5040); do
  [ ! -e stop ] && [ ! -e "$userstop" ] || break
  read -r up rest </proc/uptime
  [ "${up%.*}" -lt "$deadline" ] || break
  read -r temp <"$bat/temp"
  read -r cap <"$bat/capacity"
  read -r current <"$bat/current_now"
  read -r voltage <"$bat/voltage_now"
  read -r charge <"$bat/charge_counter"
  read -r status <"$bat/status"
  charging=0; [ "$status" != Charging ] || charging=1
  panel=$(pidof -s dev.idroid.panel || echo 0)
  lab=$(pidof -s dev.tianmen.duo.lab || echo 0)
  adj=$(cat /proc/"$panel"/oom_score_adj 2>/dev/null || echo 9999)
  stats=$(awk '/^MemFree:/ {f=$2} /^MemAvailable:/ {a=$2} /^full / {split($2,p,"=")} END{printf "%d,%d,%.2f", f,a,p[2]}' /proc/meminfo /proc/pressure/memory)
  mem=$(for n in "$cg/ios/memory.current" "$cg/ios/memory.swap.current" "$cg/ios/cpu.stat" "$cg/ios/memory.low" "$cg/memory.low" /sys/fs/cgroup/apps/memory.low; do
    if read -r x y rest 2>/dev/null <"$n"; then [ "$x" != usage_usec ] || x=$y; printf '%s,' "$x"; else printf '%s,' -1; fi
  done)
  advance "$duo/gpu-host.log" "$gpos" "$gi"
  gi=$ino; gpos=$pos; gs=$start; missed=$partial
  advance "$duo/ikernel.log" "$kpos" "$ki"
  ki=$ino; kpos=$pos; ks=$start; missed=$((missed+partial))
  counts=$({ slice "$duo/gpu-host.log" "$gpos" "$gs"; printf '\n'; slice "$duo/ikernel.log" "$kpos" "$ks"; } | awk '
    /^gpu-host: the display: [0-9]+ frames to the app in / {f+=$4;for(i=1;i<=NF;i++){if($i=="dropped,")d+=$(i-1);if($i=="waits")w+=$(i-1)}}
    /^gpu-host: the frame hint: [0-9]+ frames in .* at the median \(longest / {n++; t=$21+0; if(t>max)max=t; if(t>33)slow++}
    /push service started/{a++} /push transport/{p++}
    /planes: (GL retry|GL reset|output allocation failed|delivery stalled)/{g++}
    END{printf "%d,%d,%d,%d,%.2f,%d,%d,%d,%d",f,d,w,n,max,slow,a,p,g}')
  echo "$(date +%s),$up,$panel,$adj,$lab,$temp,$cap,$current,$voltage,$charge,$charging,$stats,$mem$counts,$missed" >>"$file"
  [ "$temp" -lt 440 ] && [ "$cap" -gt 10 ] || break
  # Deliver an aggregate only while the dashboard is visible. Never start a process.
  if [ "$lab" -gt 0 ] && [ "$(cat /proc/"$lab"/oom_score_adj 2>/dev/null || echo 1)" = 0 ]; then
    set -- $(tail -n 7 "$file" | awk -F, 'NF==30 && $1~/^[0-9]+$/ {
      if(!first){first=$1;last=first;next}last=$1;f+=$21;d+=$22;if($25>m)m=$25}
      END{printf "%d %d %d %d",last-first,f,d,int(m+0.5)}')
    if [ "$1" -gt 0 ] && [ "$1" -le 3600 ]; then
      timeout 3 am broadcast --receiver-registered-only -p dev.tianmen.duo.lab \
        -a dev.tianmen.duo.lab.SAMPLE --ei secs "$1" --ei frames "$2" \
        --ei drops "$3" --ei maxms "$4" >/dev/null 2>&1 || :
    fi
  fi
  sleep 10
done
