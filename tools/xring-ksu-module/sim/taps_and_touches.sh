#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
S=$(mktemp -d); HERE=$(cd "$(dirname "$0")" && pwd); BOOSTD=$HERE/../bin/idroid-boostd.sh
W=$S/m5; mkdir -p $W/devfreq/gpufreq_{core,top}; for c in core top; do echo 119000000 > $W/devfreq/gpufreq_$c/min_freq; echo 1593600000 > $W/devfreq/gpufreq_$c/max_freq; echo 1 > $W/devfreq/gpufreq_$c/cur_freq; done; echo "119000000 748000000 976000000 1593600000" > $W/devfreq/gpufreq_core/available_frequencies; mkfifo $W/switch.fifo
python3 -I - $W "$BOOSTD" <<'E'
import sys
s=open(sys.argv[2]).read()
i=s.index('# The GPU\'s floor as an app opens or closes.'); j=s.index('# The kernel\'s multi-generational LRU.')
b=s[i:j]
# a sysfs file that refuses writes while "stuck" exists
b=b.replace('set_floor() { is_floor "$2" && echo','set_floor() { is_floor "$2" && [ ! -e stuck ] && echo')
open(sys.argv[1]+'/t.sh','w').write('log() { echo "LOG $*"; }\nPKG=x\n'+b+'\nstart_floor; sleep 42; stop_floor 2>/dev/null; echo stopped\n')
E
cd $W; export SWITCH_FIFO=$W/switch.fifo DEVFREQ=$W/devfreq FLOOR_STATE=$W/st FLOOR_COUNT=$W/cnt NO_CORES=$W/no TOUCH_TOO=$W/tt NO_FLOOR=$W/nf
(timeout 50 mksh t.sh 2>&1 | grep -v "cannot remove") & sleep 1.2
C=devfreq/gpufreq_core/min_freq; T=devfreq/gpufreq_top/min_freq
w() { echo $1 > switch.fifo; }; is() { v=$(($(cat $C)/1000000)); [ $v = $2 ] && echo "ok $1" || echo "BAD $1: $v want $2"; }
w s; sleep .2; is open 1593; echo 500000000 > $T; sleep 1.7; is closed 119; [ $(cat $T) = 500000000 ] && echo "ok top left alone"
sleep .8; w t; sleep .2; is touch 1593; sleep .2; w t; sleep .2; is half 748; echo 1000000000 > $C; sleep .3; is "system's higher" 1000; echo 300000000 > $C; sleep .3; is "raised over 300" 748; sleep 1.4; is "system's 300 back" 300; echo 119000000 > $C
sleep 2; w s; sleep .3; echo 1000000000 > $C; sleep .3; is again 1593; sleep 1.5; is "system's 1000 back" 1000; echo 119000000 > $C
sleep 2.2; w s; sleep .3; : > stuck; sleep 1.7; is stuck 1593; cat st; rm stuck; sleep 1.5; is "tried again" 119; cat st
w s; sleep .3; echo 800000000 > devfreq/gpufreq_core/max_freq; echo 119000000 > $C; sleep .3; is "heat's ceiling" 800; sleep 1.5; is back 119; echo 1593600000 > devfreq/gpufreq_core/max_freq
sleep 1; for i in $(seq 21); do w t; w s; sleep .25; done; is "let go at 5 s" 119
echo 400000000 > $C; sleep 2.2; w s; sleep 1.9; is "back to 400" 400; sleep 10.8; is "settled" 119
wait %1; is end 119
