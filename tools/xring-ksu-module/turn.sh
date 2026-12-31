#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 轮到用户动手时，打开小米备忘录写字告诉用户；用户按一下音量减键就继续；做完再打开备忘录说结束。
#   sh turn.sh try                          开测前试一次：备忘录打不打得开、认不认得音量减键
#   sh turn.sh play 目录 编号 秒数 "说明"   轮到用户 -> 等按键 -> heat_test.sh play -> 说结束
#   sh turn.sh ask "说明"                   轮到用户 -> 等用户做完按键 -> 说结束
#   sh turn.sh say "文字"                   只打开备忘录写一段话
# 返回 0 正常；2 备忘录没打开；3 等了 10 分钟没有按键。不读备忘录里的任何内容。
HERE=$(cd "$(dirname "$0")" && pwd); N=com.miui.notes
buzz() { cmd vibrator_manager synced -f oneshot "$1" </dev/null >/dev/null 2>&1; }
say() {
  am start -a android.intent.action.SEND -t text/plain -p $N --es android.intent.extra.TEXT "$1" </dev/null >/dev/null 2>&1
  n=0
  while [ $n -lt 8 ]; do
    dumpsys window 2>/dev/null | grep -m1 mCurrentFocus | grep -q "$N" && { buzz 600; return 0; }
    sleep 1; n=$((n + 1))
  done
  buzz 600
  echo "备忘录没有自动打开。请你自己打开备忘录，新建一条，写上："; echo "$1"
  return 2
}
# 有音量减键的输入设备，触摸屏除外
keys() {
  getevent -pl 2>/dev/null | awk '
    /^add device/ { if (d != "" && k && !t) print d; d = $NF; k = t = 0 }
    /KEY_VOLUMEDOWN/ { k = 1 } /ABS_MT_/ { t = 1 }
    END { if (d != "" && k && !t) print d }'
}
wait_key() {
  K=$(keys); [ -n "$K" ] || { echo "找不到音量减键"; return 3; }
  f=/data/local/tmp/turn.$$; rm -f $f; pids=""
  for d in $K; do
    ( while [ ! -e $f ]; do timeout 30 getevent -lc 1 "$d" 2>/dev/null | grep -q 'KEY_VOLUMEDOWN.*DOWN' && : > $f; done ) &
    pids="$pids $!"
  done
  n=0; while [ ! -e $f ] && [ $n -lt 1200 ]; do sleep 0.5; n=$((n + 1)); done
  ok=3; [ -e $f ] && ok=0
  : > $f; kill $pids 2>/dev/null; rm -f $f
  [ $ok = 0 ] && buzz 150 || echo "等了 10 分钟，没有按音量减键"
  return $ok
}
BACK="（看完请从最近任务回到 iDroid，不要划掉它）"
case $1 in
  try) say "【测试】能看到这段话，就请按一下音量减键。" || exit 2; wait_key || exit 3
       echo "备忘录和音量减键都正常";;
  say) say "$2";;
  play)
    [ $# -ge 5 ] || { echo '用法: sh turn.sh play 目录 编号 秒数 "说明"'; exit 1; }
    say "【轮到你了】$5
歌开始后，按一下音量减键，手机轻震一下就是开始录了。接着正常打，不要停。
录完会自动跳回备忘录，看到“结束了”再停手。$BACK" || exit 2
    wait_key || exit 3
    sh "$HERE/heat_test.sh" play "$2" "$3" "$4"; r=$?
    if [ $r = 0 ]; then say "【结束了】$3 录好了，可以停手。接下来不用管，等下一次提示。"; else say "【没录成】$3 出错了，先停手，等小鱼处理。"; fi
    exit $r;;
  ask)
    say "【轮到你了】$2
全部做完后，按一下音量减键。$BACK" || exit 2
    wait_key || exit 3
    say "【结束了】收到。把结果告诉小鱼，接下来不用管，等下一次提示。";;
  *) sed -n '4,8p' "$0"; exit 1;;
esac
