#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
. "$1"
cc_check 439 65535 10 1
cc_check 439 65536 10 1
cc_check 439 65535 10 1
cc_check 439 65535 9 1
cc_check 439 65535 10 1
if cc_check 290 16384 18 1; then exit 1; fi
if cc_check 290 300000 0 0; then exit 1; fi
[ "$cc_reason" = pressure ]
cc_reason=
if cc_check 440 100000 0 1; then exit 1; fi
[ "$cc_reason" = temperature ]
cc_reason=
if cc_check 300 "" 1 1; then exit 1; fi
[ "$cc_reason" = missing ]
cc_reason=
if cc_check 300 100000 1 0; then exit 1; fi
[ "$cc_reason" = foreground ]
trace=$(mktemp)
trap 'rm -f "$trace"' EXIT
frame="plane stages: swap 12 layers 1 sync+resize 500 us render+submit 800 us"
echo "$frame busy 0 ok 1" > "$trace"
cc_offset=$(wc -c < "$trace")
cc_last=100
echo "$frame busy 1 ok 1" >> "$trace"
echo "$frame busy 0 ok 0" >> "$trace"
cc_progress "$trace" 102.99
[ "$cc_last" = 100 ]
if cc_progress "$trace" 103; then exit 1; fi
echo "$frame busy 0 ok 1" >> "$trace"
cc_progress "$trace" 104
[ "$cc_last" = 104 ]
cc_progress "$trace" 106
if cc_progress "$trace" 107; then exit 1; fi
: > "$trace"
if cc_progress "$trace" 108; then exit 1; fi
echo PASS

for phase in 0 2; do
  echo "touch path: ms=12 panel=1 active=1 phase=$phase edge=1 hid=1 entered=4 queued=4 taken=4 done=3" >> "$trace"
done
cc_route "$trace" innercc 0
if cc_route "$trace" cc 0 || cc_route "$trace" innercc 1; then exit 1; fi
for bad in active=0 phase=3 hid=0; do
  sed "s/${bad%=*}=[0-9]/$bad/" "$trace" | if cc_route /dev/stdin innercc 0; then exit 1; fi
done
echo route-PASS

# Four swaps over two gesture intervals can just be an idle clock.
for rate in 1 2; do
  : > "$trace"
  for i in 0 1 2 3 4 5; do
    count=$((i*rate))
    echo "touch path: ms=$i panel=1 active=1 phase=$((i%2*2)) edge=1 hid=1 entered=$count queued=$count taken=$count done=$count" >> "$trace"
  done
  if [ "$rate" = 1 ]; then
    if cc_route "$trace" innercc 2; then exit 1; fi
  else
    cc_route "$trace" innercc 2
  fi
done
echo progress-PASS
cc_timely 100 102.99
if cc_timely 100 103 || cc_timely 100 99 || cc_timely "" 101; then exit 1; fi
echo timing-PASS

if cc_home_seen "$trace"; then exit 1; fi
echo 'widgets SpringBoard: 1 HomeScreenEventLogger logWidgetDidAppear:status' > "$trace"
cc_home_seen "$trace"
open='widgets SpringBoard: 2 Updating control center window visibility - hidden:NO alpha:1'
close='widgets SpringBoard: 3 Updating control center window visibility - hidden:YES alpha:1'
contact='touch path:'
printf '%s\n' "$open" "$contact" "$contact" > "$trace"
if cc_visibility 1 < "$trace"; then exit 1; fi
printf '%s\n' "$open" "$open" >> "$trace"
cc_visibility 1 < "$trace"
printf '%s\n' "$contact" "$contact" >> "$trace"
if cc_visibility 2 < "$trace"; then exit 1; fi
echo "$close" >> "$trace"
cc_visibility 2 < "$trace"
echo visibility-PASS

sleep() { echo "$1"; }
[ "$(cc_settle v2.3.8 innercc short 1)" = 1.25 ]
[ "$(cc_settle v2.3.8 innercc short 0)" = 0.85 ]
[ "$(cc_settle v2.3.8 innercc long 1)" = 0.85 ]
[ "$(cc_settle v2.3.7 innercc short 1)" = 0.85 ]
[ "$(cc_settle v2.3.8 cc short 1)" = 0.85 ]
echo cadence-PASS

cc_reason=; cc_bad=0; cc_previous_pressure=0
cc_pressure_sample 42
if cc_check 279 32088 18 1; then exit 1; fi
[ "$cc_reason" = pressure ]
cc_reason=; cc_bad=0; cc_previous_pressure=0
cc_check 279 32088 18 1
if cc_pressure_sample 42; then exit 1; fi
cc_reason=; cc_bad=0; cc_previous_pressure=0
cc_pressure_sample 42
cc_pressure_sample 0
cc_pressure_sample 42
if cc_pressure_sample 42; then exit 1; fi
cc_reason=
if cc_pressure_sample 2; then exit 1; fi
[ "$cc_reason" = missing ]
echo interleaved-pressure-PASS
