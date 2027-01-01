# beside v224.sh: notes how long ikernel.log was at each of its steps, and keeps the log before iDroid is opened again
D=/data/local/tmp/v2.2.4; L=/data/data/dev.idroid.panel/files/duo/ikernel.log; S=/data/local/tmp/v224side; mkdir -p $S; : > $S/marks; seen=0; t=0
while [ $t -lt 1100 ]; do
  n=$(wc -l < $D/progress 2>/dev/null || echo 0)
  if [ "$n" -gt $seen ]; then
    seen=$((seen + 1)); x=$(sed -n ${seen}p $D/progress)
    case "$x" in *重新打开*) [ $seen -gt 1 ] && cp $L $S/ikernel.AB.log;; *还原设置*) cp $L $S/ikernel.C.log;; esac
    echo "$(wc -l < $L) $x" >> $S/marks
    case "$x" in *全部完成*) break;; esac
  fi
  sleep 1; t=$((t + 1))
done