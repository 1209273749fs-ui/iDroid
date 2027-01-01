#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Source before the first gesture. Call cc_sample once per second from one
# process, never in a subshell. First failure persists through restoration.
cc_bad=0
cc_reason=
cc_check() {
  [ -z "$cc_reason" ] || return 1
  case "$1:$2:$3:$4" in
    *[!0-9:]*|:*|*::*|*:) cc_reason=missing;;
    *)
      if [ "$1" -ge 440 ]; then cc_reason=temperature
      elif [ "$4" != 1 ]; then cc_reason=foreground
      elif [ "$2" -lt 65536 ] && [ "$3" -ge 10 ]; then
        cc_bad=$((cc_bad+1))
        if [ "$cc_bad" -ge 2 ]; then cc_reason=pressure; fi
      else cc_bad=0
      fi;;
  esac
  [ -z "$cc_reason" ]
}
cc_sample() {
  local temp free psi top
  temp=$(cat /sys/class/power_supply/battery/temp 2>/dev/null)
  free=$(awk '$1=="MemFree:" {print $2;exit}' /proc/meminfo)
  psi=$(awk '$1=="full" && $2 ~ /^avg10=[0-9]+[.][0-9]+$/ {split($2,a,"=");print int(a[2]);exit}' /proc/pressure/memory)
  top=$(dumpsys activity activities 2>/dev/null | grep -c 'topResumedActivity.*dev[.]idroid[.]panel/')
  if ! cc_check "$temp" "$free" "$psi" "$top"; then
    echo "STOP $cc_reason t=$temp free=$free full=$psi top=$top"
    return 1
  fi
}
