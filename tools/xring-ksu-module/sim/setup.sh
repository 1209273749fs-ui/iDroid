# SPDX-License-Identifier: GPL-3.0-or-later
# A stand-in for the GPU's files and the pipe, around the clock part of idroid-boostd.sh. Needs mksh.
W=$(mktemp -d -p $S); mkdir -p $W/devfreq/gpufreq_core $W/devfreq/gpufreq_top; for c in core top; do echo 119000000 > $W/devfreq/gpufreq_$c/min_freq; echo 1593600000 > $W/devfreq/gpufreq_$c/max_freq; echo 1 > $W/devfreq/gpufreq_$c/cur_freq; done; echo "119000000 748000000 1593600000" > $W/devfreq/gpufreq_core/available_frequencies; mkfifo $W/switch.fifo
python3 -I - $W "$SECS" "$BOOSTD" <<'E'
import sys
s=open(sys.argv[3]).read()
i=s.index("# The GPU's floor as an app opens or closes."); j=s.index("# The kernel's multi-generational LRU.")
b=s[i:j].replace('read -r v 2>/dev/null < "$DEVFREQ/$1/min_freq"','[ -e noread ] || read -r v 2>/dev/null < "$DEVFREQ/$1/min_freq"')
open(sys.argv[1]+'/t.sh','w').write('log() { echo "LOG $*" >> log; }\nPKG=x\n'+b+'\nstart_floor; sleep '+sys.argv[2]+'; stop_floor 2>/dev/null\n')
E
cd $W; export SWITCH_FIFO=$W/switch.fifo DEVFREQ=$W/devfreq FLOOR_STATE=$W/st/f FLOOR_COUNT=$W/cnt NO_CORES=$W/no TOUCH_TOO=$W/tt NO_FLOOR=$W/nf; mkdir st
C=devfreq/gpufreq_core/min_freq
w() { printf "$1" > switch.fifo; }; v() { echo $(($(cat $C)/1000000)); }; is() { [ $(v) = $2 ] && echo "ok $1" || echo "BAD $1: $(v) want $2"; }
run() { (timeout $((SECS+8)) mksh t.sh >/dev/null 2>&1) & sleep 1; }
