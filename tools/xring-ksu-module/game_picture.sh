#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 游戏贴图错误：同一个画面看两次。A 是平时的样子，B 关掉我们自己加的几项画面优化。
# B 正常了，错在我们的优化；B 还是错，看日志里显卡驱动拒绝了什么。
#   sh game_picture.sh a          开始 A（重新打开 iDroid）
#   sh game_picture.sh shot 名字   截一张图（A、B 用同样的名字）
#   sh game_picture.sh b          收好 A 的日志，开始 B（又重新打开一次）
#   sh game_picture.sh end        收好 B 的日志，全部还原，打包
P=dev.idroid.panel; F=/data/data/$P/files/duo; D=/data/local/tmp/game_picture; OUT=/sdcard/Download/game_picture.tgz
[ "$(id -u)" = 0 ] || { echo "要用 root 运行：su -mm -c 'sh $0 …'"; exit 1; }
ARGS=$F/gpu-host.args; LOG=$F/gpu-host.log
mkdir -p $D; G=$(cat $D/group 2>/dev/null)

restart() {
  am force-stop $P </dev/null >/dev/null 2>&1; sleep 12
  l=$(wc -l < $F/session.log 2>/dev/null || echo 0)
  am start -n $P/.MainActivity </dev/null >/dev/null 2>&1; echo "正在重新打开 iDroid，约 1 分钟……"
  n=0; while [ $n -lt 150 ]; do tail -n +$((l + 1)) $F/session.log 2>/dev/null | grep -q shown && break; sleep 1; n=$((n + 1)); done
  [ $n -lt 150 ] || { echo "【停】2 分半了 iOS 桌面还没出来。看一下屏幕，把看到的写下来。要还原就运行 end"; exit 1; }
}
put_back() { # 原来有文件就放回去，没有就删掉
  [ -e $D/saved ] || return 0
  if [ -s $D/args.bak ]; then cat $D/args.bak > $ARGS; else rm -f $ARGS; fi
  rm -f $D/saved
}
keep() { # 这一组的日志，和驱动崩了、拒绝了哪些绘制
  cp $LOG $D/$G.gpu.log 2>/dev/null
  tail -n 4000 $F/ikernel.log 2>/dev/null | grep -aiE 'gpu|metal|jetsam|memory' | tail -n 200 > $D/$G.ikernel.txt
  grep -aE 'with signal|pipeline not made|refused|unsupported|precision note|DEVICE_LOST' $D/$G.gpu.log 2>/dev/null | sed -E 's/^[0-9TZ:.-]+ //' | sort | uniq -c | sort -rn | head -n 60 > $D/$G.refused.txt
  echo "$G 组：$(wc -l < $D/$G.refused.txt) 种拒绝或降级"
}
case $1 in
  a) [ -z "$G" ] || { echo "已经开始过了（$G 组）。要重来：先运行 end"; exit 1; }
     rm -f $D/*; if [ -e $ARGS ]; then cp $ARGS $D/args.bak; else : > $D/args.bak; fi; : > $D/saved
     echo A > $D/group; restart
     echo "A 组开始。打开游戏，走到贴图有错的地方，停住，运行：sh $0 shot 1";;
  shot) [ -n "$G" ] || { echo "先运行 a"; exit 1; }
     n=$(echo "${2:-1}" | tr -cd 'A-Za-z0-9_'); screencap -p $D/$G.$n.png && echo "$(date +%H:%M:%S) $G.$n" >> $D/shots.txt && echo "已截图 $D/$G.$n.png";;
  b) [ "$G" = A ] || { echo "先做完 A 组"; exit 1; }
     keep; cat $D/args.bak > $ARGS; [ -s $ARGS ] && echo >> $ARGS
     for e in RVG_FUSE=0 M2V_JOIN_SCRATCH=0 M2V_COMPRESS_COLORS=0; do printf '%s\n' --env $e >> $ARGS; done
     chmod 644 $ARGS; echo B > $D/group; restart
     echo "B 组开始（会比平时卡一点，正常）。走到同一个地方，停住，用同样的名字截图：sh $0 shot 1";;
  end) [ -n "$G" ] && keep; put_back; rm -f $D/group; tar -czf $OUT -C /data/local/tmp game_picture && echo "打包好了：$OUT"; restart
     echo "已经还原。";;
  *) sed -n 's/^#   //p' "$0";;
esac
