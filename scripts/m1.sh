# $1 the name; starts heat_test play 40 when fingers have tapped fast for 12 s, or at volume-down; stops at 42 degrees
G=$1; D=/data/local/tmp/v2.2.4; F=/data/data/dev.idroid.panel/files/duo; O=/data/local/tmp/cc-play; L=$O/$G.txt; mkdir -p $O; echo $$ > $O/pid; : > $L; hit=0; go=0
buzz() { i=0; while [ $i -lt $1 ]; do cmd vibrator_manager synced -f oneshot 300 </dev/null >/dev/null 2>&1; sleep 0.6; i=$((i + 1)); done; }
echo "$(date +%T) waiting" >> $L; end=$(($(date +%s) + 1500))
( timeout 1500 getevent -lc 400 /dev/input/event2 2>/dev/null | while read -r x; do case "$x" in *VOLUMEDOWN*DOWN*) : > $O/key;; esac; done ) &
while [ $(date +%s) -lt $end ]; do
  c=$(timeout 4 getevent -l /dev/input/event7 2>/dev/null | grep ABS_MT_TRACKING_ID | grep -vc ffffffff)
  [ "$c" -gt 0 ] && echo "$(date +%T) touches $c" >> $L
  [ "$c" -ge 7 ] && hit=$((hit + 1)) || hit=0
  [ $hit -ge 3 ] && { go=1; echo "$(date +%T) began by taps" >> $L; break; }
  [ -e $O/key ] && { go=1; echo "$(date +%T) began by key" >> $L; break; }
done
if [ $go = 1 ]; then
  t=$(cat /sys/class/power_supply/battery/temp); echo "temp $t" >> $L
  if [ $t -ge 420 ]; then echo "too hot, not recorded" >> $L; buzz 5; else
    screencap -p $O/$G.start.png 2>/dev/null
    sh /data/local/tmp/kit224b/heat_test.sh play $D $G 40 >> $L 2>&1 & H=$!
    while kill -0 $H 2>/dev/null; do [ $(cat /sys/class/power_supply/battery/temp) -ge 420 ] && { echo "$(date +%T) 42 degrees, stopped" >> $L; kill $H; break; }; sleep 1; done; wait $H 2>/dev/null
    cp $F/gpu-host.log $O/$G.gpu-host.log; cp $F/ikernel.log $O/$G.ikernel.log; echo "temp $(cat /sys/class/power_supply/battery/temp)" >> $L; buzz 2
  fi
fi
echo "$(date +%T) finished" >> $L; for x in $(pgrep getevent); do tr '\0' ' ' < /proc/$x/cmdline | grep -q 'getevent -lc 400 /dev/input/event2' && kill $x; done; rm -f $O/key