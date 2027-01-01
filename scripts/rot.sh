# notes each change of the phone's direction while iDroid is in front, with a picture 1.5 s later; ends by itself after 15 minutes
O=/data/local/tmp/cc-rot; L=/data/data/dev.idroid.panel/files/duo/ikernel.log; mkdir -p $O; echo $$ > $O/pid; was=; n=0; end=$(($(date +%s) + 900))
while [ $(date +%s) -lt $end ] && [ ! -e $O/stop ]; do
  r=$(dumpsys window displays | grep -o 'mCurrentRotation=[A-Z_0-9]*' | head -n 1); s=$(wm size | tail -n 1 | grep -o '[0-9]*x[0-9]*'); now="$r $s"
  if [ "$now" != "$was" ]; then
    was=$now; sleep 1.5
    if dumpsys window | grep mCurrentFocus | grep -q dev.idroid.panel; then
      n=$((n + 1)); screencap -p $O/$n.png 2>/dev/null; echo "$n $(date +%T) $now held: $(grep -a 'device is held as' $L | tail -n 1 | grep -o '[0-9]*$')" >> $O/list
    fi
  fi
  sleep 0.3
done