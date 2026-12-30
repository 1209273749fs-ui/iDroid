#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v2.0.4.sh 目录。只读。
D=${1:?用法: sh check_v2.0.4.sh 目录}
cd "$D" || exit 1
BAD=0; SKIP=0
bad() { echo "不合格：$*"; BAD=$((BAD + 1)); }
size() { [ -f "$1" ] && wc -c < "$1" | tr -d ' ' || echo 0; }
need() { n=$(size "$1"); [ "$n" -ge "$2" ] || bad "$1 缺失或太小（$n 字节，至少 $2）：$3"; }
# $1: 组和段，$2: 至少几帧，$3: 1 表示只算停了 0.7 秒以上之后的头 12 帧
latency() {
  grep -a "^frames: .* swaps in" "$1.log" 2>/dev/null | sed 's/.*); //' | tr ' ' '\n' | tr -d '<' |
    awk -F+ -v rest="$3" 'NF == 2 {if ($1 >= 700) {left = 12; seen = 1} if (rest ? left-- > 0 : $1 < 100) print $2 + 0}' | sort -n |
    awk -v g="$1" -v least="$2" '{v[NR] = $1} END {if (NR < least) {print "不够 " NR; exit} printf "信息：%s 每帧延迟（%d 帧）：一半在 %d 毫秒内，四分之三在 %d 内，九成在 %d 内，最差 1%% 是 %d\n", g, NR, v[int((NR + 1) * .5)], v[int((NR + 1) * .75)], v[int(NR * .9)], v[int(NR * .99)]}' > lat.tmp
  grep -q "^信息" lat.tmp || bad "$1.log 里要算的帧数$(cat lat.tmp)，至少 $2：次数不够，或 --log frames 没有生效"
  grep "^信息" lat.tmp; rm -f lat.tmp
}
# 一段时间里内存回收的次数，和回收设置对不对
memory() {
  m0=$1.mem0; m1=$1.mem1
  [ -s $m0 ] && [ -s $m1 ] || { bad "$1 没有内存记录"; return; }
  read -r lru swap < $m1; lru=${lru#lru_gen=}; swap=${swap#swappiness=}
  on=0; [ -n "$lru" ] && on=$((lru & 1))
  want=60; [ "$2" = old ] && want=10
  [ "$swap" = $want ] || bad "$1 的 swappiness 是 $swap，这组应为 $want"
  [ $on = 0 ] || bad "$1 新回收算法开着（$lru），这一轮应当关着"
  awk -v g=$1 'NR == FNR {v[$1] = $2; next} {d[$1] = $2 - v[$1]} END {printf "信息：%s 回收：自己动手腾内存 %d 次，扫描 %d 万页，文件页丢了又读回 %d，匿名页换回 %d\n", g, d["allocstall_normal"] + d["allocstall_movable"] + d["allocstall_dma"] + d["allocstall_dma32"], (d["pgscan_kswapd"] + d["pgscan_direct"]) / 10000, d["workingset_refault_file"], d["pswpin"]}' $m0 $m1
}
check() {
  p=$(cat package.txt 2>/dev/null); [ -n "$p" ] && grep -q "$p" boot.txt 2>/dev/null || bad "package.txt 和 boot.txt 的版本数字不一致"
  end=0
  for g in A B C; do
    w=0; t=on; r=new; [ $g = B ] && { w=1; t=off; r=old; }
    [ "$(cat $g.touch 2>/dev/null)" = $t ] || bad "$g 组的触摸提速应为 $t"
    for n in 1 0 2 3; do
      s=$(sed -n 1p $g$n.time 2>/dev/null); e=$(sed -n 2p $g$n.time 2>/dev/null)
      least=28; [ $n = 0 ] && least=16; [ $n = 2 ] && least=70; [ $n = 3 ] && least=60
      [ "$((${e:-0} - ${s:-0}))" -ge $least ] || bad "$g$n 只用了 $((${e:-0} - ${s:-0})) 秒，至少 $least 秒"
      [ "${s:-0}" -ge "$end" ] && [ "${s:-0}" -gt 0 ] || bad "$g$n 不在上一段之后"
      end=${e:-0}
      [ "$(grep -c -x -e '--no-snapshots-behind' $g$n.args 2>/dev/null)" = $w ] || bad "$g$n.args 里的开关不对，应有 $w 行 --no-snapshots-behind"
      [ "$(grep -c -x -e 'IDROID_SLABS_CALM=0' $g$n.gpuargs 2>/dev/null)" = $w ] || bad "$g$n.gpuargs 里的开关不对，应有 $w 行 IDROID_SLABS_CALM=0"
      grep -q -x -e frames $g$n.args 2>/dev/null || bad "$g$n.args 里没有 frames"
      [ "$(cat $g$n.floor 2>/dev/null)" = on ] || bad "$g$n 的开关提速不对，应为 on"
      need $g$n.log 1000 "$g$n"
    done
    memory ${g}1 $r; memory ${g}0 $r; memory ${g}3 $r
    s=$(sed -n 2p ${g}1.time 2>/dev/null); e=$(sed -n 1p ${g}0.time 2>/dev/null)
    [ "$((${e:-0} - ${s:-0}))" -ge 85 ] || bad "${g}0 之前只静置了 $((${e:-0} - ${s:-0})) 秒，至少 90 秒"
    grep -a "m2v-slabs" ${g}0.gpu.log 2>/dev/null | tail -n 1 | sed "s/.*miss=/信息：${g}0 显存池 miss=/"
    latency ${g}1 200 0; latency ${g}0 80 0; latency ${g}2 60 1; latency ${g}3 400 0
    [ "$(grep -c . $g.slides 2>/dev/null)" = 8 ] || bad "$g.slides 应有 8 行"
    n=$(grep -c . $g.clocks 2>/dev/null); [ "${n:-0}" -ge 400 ] || bad "$g.clocks 只有 ${n:-0} 行，至少 400 行"
    # 每次滑动开始后 0.1 到 0.6 秒的显卡频率
    awk -v g=$g 'NR == FNR {at[NR] = $1; all = NR; next} FNR > 1 {for (i = 1; i <= all; i++) if ($1 > at[i] + .1 && $1 < at[i] + .6) {n++; c += $2; if ($3 >= 1500) f++}}
      END {if (!n) exit 1; printf "信息：%s 组起手半秒显卡平均 %d MHz，下限抬高的占 %d%%\n", g, c / n, 100 * f / n; exit g == "B" ? f / n > .2 : f / n < .3}' $g.slides $g.clocks ||
      bad "$g 组起手时显卡下限和设置不符：$([ $g = B ] && echo 不该抬高 || echo 应当抬高)"
  done
  grep -q "手指碰屏幕时也抬高显卡最低频率：已打开" idroid-boost.log 2>/dev/null || bad "模块日志里没有打开触摸提速的记录"
  need recC/opens.pftrace.gz 1000000 S08; need recC/opens.perf.gz 1000000 S08
  grep -q -x -e 'M2V_TRACE_PASSES=4' D.gpuargs 2>/dev/null || bad "D.gpuargs 里没有 M2V_TRACE_PASSES=4"
  for m in appstore pages scroll switcher control notify end; do
    [ "$(grep -c " $m\$" D.marks 2>/dev/null)" = 1 ] || bad "D.marks 里 $m 应当正好一行"
  done
  gzip -dc D.gpu.log.gz 2>/dev/null > trace.tmp
  n=$(grep -ac '^m2v-passes' trace.tmp); [ "${n:-0}" -ge 200 ] || bad "D.gpu.log.gz 只有 ${n:-0} 条分段记录，至少 200 条"
  grep -a '^m2v-passes' trace.tmp | grep -q '<0:' || bad "分段记录里没有贴图大小，装的不是 v2.0.4"
  rm -f trace.tmp
  need lru.txt 1 S01; need exit.txt 20 S07; [ -d oom-v1.15 ] || bad "S00 的证据没有留"; need ikernel.log 20000 S07; need gpu-host.log 5000 S07; need idroid-boost.log 100 S07; need idroid-thermal.log 100 S07
  for f in args gpuargs; do
    if [ ! -f $f.after ]; then bad "$f.after 缺失"
    elif [ -f $f.bak ]; then cmp -s $f.bak $f.after || bad "$f 没有还原成原样"
    elif [ -s $f.after ]; then bad "$f 原来没有，应当删掉"; fi
  done
  if [ -f results.tsv ]; then
    for id in S02 S03 S04 S05 S06 S07 S08 S09; do
      line=$(awk -F'\t' -v id="$id" '$1 == id {l = $0} END {print l}' results.tsv)
      if [ -z "$line" ]; then bad "$id 没有记录"
      else case "$line" in *"	没测	"*) echo "没测：$id $(printf %s "$line" | cut -f5)"; SKIP=$((SKIP + 1)) ;;
                           *"	异常	"*) echo "异常：$id $(printf %s "$line" | cut -f5)" ;; esac; fi
    done
  else bad "results.tsv 缺失"; fi
  if [ "$BAD" -gt 0 ]; then echo "结论：不合格，$BAD 类问题。补做后再检查，不要改文件凑数。"
  elif [ "$SKIP" -gt 0 ]; then echo "结论：文件合格，但有 $SKIP 项没测，不能写“全部通过”。"
  else echo "结论：合格，可以交。"; fi
}
check 2>&1 | tee check.txt
