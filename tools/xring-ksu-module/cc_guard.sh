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
