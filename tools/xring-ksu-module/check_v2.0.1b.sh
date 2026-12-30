#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v2.0.1b.sh 目录。只读。
D=${1:?用法: sh check_v2.0.1b.sh 目录}
cd "$D" || exit 1
BAD=0; SKIP=0
bad() { echo "不合格：$*"; BAD=$((BAD + 1)); }
size() { [ -f "$1" ] && wc -c < "$1" | tr -d ' ' || echo 0; }
need() { n=$(size "$1"); [ "$n" -ge "$2" ] || bad "$1 缺失或太小（$n 字节，至少 $2）：$3"; }
check() {
  grep -q "提速已就位" floor_ready.txt 2>/dev/null || bad "floor_ready.txt 里没有“提速已就位”"
  end=0
  for g in A B C; do
    s=$(sed -n 1p $g.time 2>/dev/null); e=$(sed -n 2p $g.time 2>/dev/null)
    [ "$((${e:-0} - ${s:-0}))" -ge 75 ] || bad "$g 组只用了 $((${e:-0} - ${s:-0})) 秒，12 次开关至少要 75 秒"
    [ "${s:-0}" -gt "$end" ] || bad "$g 组不在上一组之后"
    end=${e:-0}
    case $g in B) w=off ;; *) w=on ;; esac
    [ "$(cat $g.floor 2>/dev/null)" = $w ] || bad "$g 组的提速开关不对，应为 $w"
    m=$(awk 'NR == 1 {a = $1} END {print $1 - a}' $g.count 2>/dev/null)
    [ "$(wc -l < $g.count 2>/dev/null | tr -d ' ')" = 2 ] || bad "$g.count 应当有两行"
    echo "信息：$g 组期间提速 ${m:-0} 次"
    if [ $w = on ]; then [ "${m:-0}" -ge 8 ] || bad "$g 组提速只有 ${m:-0} 次，提速没有生效或中途重启过模块"
    else [ "${m:-0}" = 0 ] || bad "B 组不应该提速，却有 ${m:-0} 次"; fi
    grep -a "^frames: .* swaps in" $g.log 2>/dev/null | sed 's/.*); //' | tr ' ' '\n' | tr -d '<' |
      awk -F+ 'NF == 2 && $1 < 34 {print $2 + 0}' | sort -n |
      awk -v g=$g '{v[NR] = $1} END {if (NR < 300) {print "不够"; exit} printf "信息：%s 组每帧延迟（%d 帧）：一半在 %d 毫秒内，四分之三在 %d 内，九成在 %d 内，最差 1%% 是 %d\n", g, NR, v[int(NR * .5)], v[int(NR * .75)], v[int(NR * .9)], v[int(NR * .99)]}' > lat.tmp
    grep -q "^不够" lat.tmp && bad "$g.log 里动画帧数不够 300：开关次数不够，或 --log frames 没有生效"
    grep "^信息" lat.tmp; rm -f lat.tmp
  done
  for g in A B C S; do
    need $g.log 1000 "$g 组"; need $g.gpu.log 5000 "$g 组"
    need rec$g/opens.pftrace.gz 1000000 "$g 组录制第 1 段"; need rec$g/opens.perf.gz 1000000 "$g 组录制第 2 段"
    n=$(grep -c . $g.clocks 2>/dev/null); [ "${n:-0}" -ge 100 ] || bad "$g.clocks 只有 ${n:-0} 行，至少 100 行"
    awk -v g=$g 'NR > 1 {if ($2 > m) m = $2; if ($3 > f) f = $3; if ($5 > d) d = $5} END {printf "信息：%s 组显卡最高 %d MHz，下限最高到过 %d，内存最高 %d\n", g, m, f, d}' $g.clocks 2>/dev/null
  done
  awk 'NR > 1 && $3 >= 1300 {n++} END {exit n < 10}' A.clocks 2>/dev/null || bad "A 组的显卡下限没有真的抬高"
  grep -c "v1.10 启动成功" idroid-boost.log 2>/dev/null | awk '{print "信息：日志里模块启动过 " $1 " 次（准备时那 1 次除外都要说明原因）"}'
  need ikernel.log 20000 S07; need gpu-host.log 20000 S07; need idroid-boost.log 100 S07; need idroid-thermal.log 100 S07
  [ -e /data/adb/idroid-no-gpu-floor ] && bad "/data/adb/idroid-no-gpu-floor 没有删掉"
  [ -f args.after ] || bad "args.after 缺失"
  if [ -f args.bak ]; then cmp -s args.bak args.after || bad "ikernel.args 没有还原成原样"
  else [ -s args.after ] && bad "ikernel.args 原来没有，应当删掉"; fi
  if [ -f results.tsv ]; then
    for id in S02 S03 S04 S05 S06 S07; do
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
