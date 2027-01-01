#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Source before the first gesture. Call cc_sample once per second from one
# process, never in a subshell. First failure persists through restoration.
cc_bad=0
cc_reason=
cc_previous_pressure=0
# The pre/post-input memory samples also count. Preserve the independent
# periodic check in cc_check so extra measurements cannot mask a stop.
cc_pressure_sample() {
  [ -z "$cc_reason" ] || return 1
  case "$1" in
    0) cc_previous_pressure=0;;
    42) [ "$cc_previous_pressure" = 0 ] || cc_reason=pressure
        cc_previous_pressure=1;;
    *) cc_reason=missing;;
  esac
  [ -z "$cc_reason" ]
}
cc_check() {
  [ -z "$cc_reason" ] || return 1
  case "$1:$2:$3:$4" in
    *[!0-9:]*|:*|*::*|*:) cc_reason=missing;;
    *)
      if [ "$1" -ge 440 ]; then cc_reason=temperature
      elif [ "$4" != 1 ]; then cc_reason=foreground
      elif [ "$2" -lt 65536 ] && [ "$3" -ge 10 ]; then
        cc_pressure_sample 42 || return 1
        cc_bad=$((cc_bad+1))
        if [ "$cc_bad" -ge 2 ]; then cc_reason=pressure; fi
      else cc_bad=0; cc_pressure_sample 0 || return 1
      fi;;
  esac
  [ -z "$cc_reason" ]
}
cc_sample() {
  local temp free psi top
  temp=$(cat /sys/class/power_supply/battery/temp 2>/dev/null)
  free=$(awk '$1=="MemFree:" {print $2;exit}' /proc/meminfo)
  psi=$(awk '$1=="full" && $2 ~ /^avg10=[0-9]+[.][0-9]+$/ {split($2,a,"=");print int(a[2]);exit}' /proc/pressure/memory)
  top=$(dumpsys -t 2 activity activities 2>/dev/null | grep -c 'topResumedActivity.*dev[.]idroid[.]panel/')
  if [ -n "${cc_record:-}" ]; then
    echo "sample $(cut -d' ' -f1 /proc/uptime) temp=$temp free=$free full=$psi top=$top" >> "$cc_record"
  fi
  if ! cc_check "$temp" "$free" "$psi" "$top"; then
    echo "STOP $cc_reason t=$temp free=$free full=$psi top=$top"
    return 1
  fi
}

# Only for traced composition during a gesture sequence. An idle desktop can
# legitimately have no frames. A submission is not proof of a displayed frame.
cc_progress() {
  local path stamp end delivered
  path=$1
  stamp=$2
  end=$(wc -c < "$path") || return 1
  if [ "$end" -lt "$cc_offset" ]; then echo "STOP trace-reset"; return 1; fi
  delivered=$(tail -c +$((cc_offset + 1)) "$path" | head -c $((end - cc_offset)) |
    grep -acE 'plane stages: swap [0-9]+ .* busy 0 ok 1' || :)
  cc_offset=$end
  echo "elapsed-clock=$stamp delivered=$delivered"
  if [ "${delivered:-0}" -gt 0 ]; then cc_last=$stamp; fi
  if awk -v t="$stamp" -v last="$cc_last" 'BEGIN {exit !(t-last >= 3)}'; then
    echo "STOP no-composition"
    return 1
  fi
}

# A single simulated finger must reach the intended active panel, down then up.
cc_route() {
  local panel
  case "$2" in innercc) panel=1;; cc) panel=0;; *) return 1;; esac
  awk -v p="$panel" -v n="$3" '
    $4 != "panel=" p || $5 != "active=1" || $6 != "phase=" (NR%2 ? 0 : 2) || $8 != "hid=1" {bad=1}
    {split($9,a,"="); split($12,b,"="); j=(NR-1)%4
     if (NR>=5 && (a[2]-entered[j]<=4 || b[2]-done[j]<=4)) quiet=1
     entered[j]=a[2]; done[j]=b[2]}
    END {if (quiet) print "STOP low-swap-progress"; exit (quiet || bad || NR != 2*(n+1))}' "$1"
}

# Bracket Android queries and input injection. Do not run a second controller.
cc_memory() {
  local dir
  dir=$1
  local parent status
  status=0
  parent=${dir%/*}
  awk -v parent="$parent/memory.stat" -v point="$2" '
    FILENAME=="/proc/uptime" {printf "mem %s %s",$1,point}
    $1=="full" && $2 ~ /^avg10=[0-9]+[.][0-9]+$/ {
      full=substr($2,7)+0; have_full=1; printf " %s %s",$2,$5
    }
    $1=="MemFree:" && $2 ~ /^[0-9]+$/ {free=$2+0; have_free=1}
    $1 ~ /^(MemTotal|MemAvailable|MemFree|SwapTotal|SwapFree|PageTables|CmaFree|SUnreclaim):$/ {printf " %s%s",$1,$2}
    # The apps group includes the panel UID. "system_" already means vmstat.
    FILENAME=="/sys/fs/cgroup/apps/memory.stat" || FILENAME=="/sys/fs/cgroup/system/memory.stat" {
      if ($1 ~ /^(pswpin|pswpout|pgscan_direct|pgscan_kswapd)$/)
        printf " %s_%s=%s",(FILENAME ~ /apps/ ? "apps" : "syscg"),$1,$2
      next
    }
    FILENAME=="/proc/vmstat" && $1 ~ /^(allocstall_normal|allocstall_movable|pgscan_direct|pgscan_kswapd|compact_stall)$/ {
      printf " system_%s=%s",$1,$2; next
    }
    FILENAME=="/proc/xgpu/gpu_memory" {
      if ($1=="mali0" && $2 ~ /^[0-9]+$/) printf " gpu_raw=%s",$2
      next
    }
    FILENAME=="/sys/block/zram0/mm_stat" {
      if ($3 ~ /^[0-9]+$/) printf " zram_used=%s",$3
      next
    }
    FILENAME==parent {
      if ($1 ~ /^(anon|file|pgmajfault|pgscan_direct|pswpin|pswpout)$/) printf " uid_%s=%s",$1,$2
      next
    }
    FILENAME ~ /cgroup.procs$/ {n++; next}
    $1=="pswpin" || $1=="pswpout" {printf " %s_%s=%s",(FILENAME=="/proc/vmstat" ? "system" : "ios"),$1,$2}
    FILENAME ~ /memory.stat$/ && $1 ~ /^(pgmajfault|pgscan_direct|workingset_refault_file|anon|file|inactive_file)$/ {
      printf " %s=%s",$1,$2
    }
    FILENAME ~ /memory.current$/ {printf " %scurrent=%s",(FILENAME ~ /\/ios\// ? "" : "uid_"),$1}
    FILENAME ~ /memory.low$/ {printf " low=%s",$1}
    END {
      printf " ios_procs=%d\n",n
      if (!have_free || !have_full) exit 2
      if (free<65536 && full>=10) exit 42
    }
  ' /proc/uptime /proc/pressure/memory /proc/meminfo /proc/vmstat /sys/fs/cgroup/apps/memory.stat /sys/fs/cgroup/system/memory.stat \
    /proc/xgpu/gpu_memory /sys/block/zram0/mm_stat "$parent/memory.stat" "$parent/memory.current" "$dir/cgroup.procs" "$dir/memory.stat" "$dir/memory.current" "$dir/memory.low" || status=$?
  if ! cc_pressure_sample "$status"; then
    echo "STOP $cc_reason point=$2"
    return 1
  fi
}
cc_timely() {
  awk -v a="$1" -v b="$2" 'BEGIN {exit !(a>0 && b>=a && b-a<3)}'
}

# Sample outside gestures. A fresh file shows publication, not consumption.
cc_marker() {
  local meta
  meta=$(run-as dev.idroid.panel stat -c '%f:%u:%s:%Y' files/duo/.xring-pressure 2>/dev/null) || meta=
  echo "$meta" | awk -F: -v uid="$1" -v now="$(date +%s)" '
    NF==4 && $1 ~ /^8[0-9a-f][0-9a-f][0-9a-f]$/ && $2==uid && $3=="0" && $4 ~ /^[0-9]+$/ && $4>0 && $4<=now {
      age=now-$4; print (age<10 ? "fresh" : "expired"); next
    }
    {print "unknown"}'
}

# This fixture's home page has widgets. Missing evidence invalidates a run,
# but does not diagnose a locked screen. Never inspect widget contents.
cc_home_seen() {
  grep -aq 'widgets SpringBoard: .*HomeScreenEventLogger logWidgetDidAppear:' "$1"
}

# Read only the current gesture window. Deduplicate repeated visibility
# reports; a down/up pair must open then close the actual control center.
cc_settle() {
  # The first close took up to 1.151 s after input returned in the reference runs.
  # Both short trials use the same cadence. No retry or extra gesture on a miss.
  if { [ "$1" = v2.3.8 ] || [ "$1" = v2.3.9 ] || [ "$1" = v2.3.10 ] || [ "$1" = v2.3.11 ] || [ "$1" = v2.3.12 ] || [ "$1" = v2.3.13 ] || [ "$1" = v2.3.14 ]; } && [ "$2" = innercc ] && [ "$3" = short ] && [ $(($4 % 2)) = 1 ]; then
    sleep 1.25
  else
    sleep 0.85
  fi
}

cc_visibility() {
  awk -v expected="$1" '
    /^touch path:/ {contacts++; next}
    /widgets SpringBoard: .*Updating control center window visibility - hidden:(NO|YES) / {
      if (!contacts) next
      state=($0 ~ /hidden:NO /)
      if (state!=shown) {
        if (contacts < 2*changes+1) bad=1
        shown=state; changes++
        if ($4 ~ /^[0-9]+[.][0-9]+$/) changed_at=$4; else changed_at="unknown"
      }
    }
    END {
      printf "visibility gestures=%d contacts=%d changes=%d open=%d\n",expected,contacts,changes,shown
      if (changes==expected && !bad && contacts==2*expected)
        print "transition",expected,changed_at
      exit (bad || contacts!=2*expected || changes!=expected || shown!=expected%2)
    }'
}

# Last GPU count before contact through the first count at/after release.
# Both use monotonic milliseconds. Keep the padding explicit.
cc_bracket() {
  awk '
    NR==FNR {
      if ($1!="touch" || $3!~/^ms=[0-9]+$/) exit 1
      t=substr($3,4)+0
      if (!n++) start=t
      if (t<finish) exit 1
      finish=t
      next
    }
    /^m2v-slabs cumulative at / {
      if (n!=12 || !start || $4!~/^[0-9]+$/ || $4+0<=last) exit 1
      last=$4+0
      if (last<=start) {base=$0; pre=start-last; next}
      if (!base) exit 1
      if (!sent++) print base
      print
      if (last>=finish) {complete=1; exit}
    }
    END {if (!complete) exit 1; print pre,last-finish > pad}
  ' pad="$3" "$1" "$2"
}
