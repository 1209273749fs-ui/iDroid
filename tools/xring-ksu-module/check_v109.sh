#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v109.sh 目录。只读。
D=${1:?用法: sh check_v109.sh 目录}
cd "$D" || exit 1
BAD=0; SKIP=0
bad() { echo "不合格：$*"; BAD=$((BAD + 1)); }
size() { [ -f "$1" ] && wc -c < "$1" | tr -d ' ' || echo 0; }
need() { n=$(size "$1"); [ "$n" -ge "$2" ] || bad "$1 缺失或太小（$n 字节，至少 $2）：$3"; }
last() { awk 'NF {l = $1} END {print l}' "$1" 2>/dev/null; }
check() {
  need version.txt 15 S01
  awk -F= '/^boot=/ {b = $2} /^package=/ {p = $2} END {exit !(b != "" && b == p)}' version.txt 2>/dev/null || bad "version.txt 两个数字不一样或缺失"
  end=0
  for g in A B C; do
    need $g.log 1000 "$g 组"
    n=$(grep -ac "swap rhythm" $g.log 2>/dev/null); [ "${n:-0}" -ge 1 ] || bad "$g.log 里没有动画数据，开关次数不够"
    s=$(sed -n 1p $g.time 2>/dev/null); e=$(sed -n 2p $g.time 2>/dev/null)
    [ "$((${e:-0} - ${s:-0}))" -ge 75 ] || bad "$g 组只用了 $((${e:-0} - ${s:-0})) 秒，12 次开关至少要 75 秒"
    [ "${s:-0}" -gt "$end" ] || bad "$g 组不在上一组之后"
    end=${e:-0}
    need rec$g/opens.pftrace.gz 1000000 "$g 组录制第 1 段"
    need rec$g/opens.perf.gz 1000000 "$g 组录制第 2 段"
    need $g.gpu.log 5000 "$g 组"
    grep -aq "frames: .* swaps in" $g.log 2>/dev/null || bad "$g.log 里没有每帧延迟，--log frames 没有生效"
    on=0
    grep -q -x -e '--no-transition-gate' $g.args 2>/dev/null && on=$((on + 1))
    grep -A1 -x -e '--swaps-pending' $g.args 2>/dev/null | grep -q -x 4 && on=$((on + 1))
    grep -q -x -e '--no-rt' $g.gpuargs 2>/dev/null && on=$((on + 1))
    grep -q -x -e 'IDROID_SLABS_KEEP_LEFT=1536' $g.gpuargs 2>/dev/null && on=$((on + 1))
    grep -q -x -e 'RVG_DOORBELL_TAKES=0' $g.gpuargs 2>/dev/null && on=$((on + 1))
    grep -q -x -e 'IDROID_REAPER_REST=0' $g.gpuargs 2>/dev/null && on=$((on + 1))
    grep -q -x -e 'RVG_FUSE=0' $g.gpuargs 2>/dev/null && on=$((on + 1))
    case $g in B) w=7 ;; *) w=0 ;; esac
    [ "$on" = "$w" ] || bad "$g 组的设置不对：七项开关里有 $on 项，应为 $w 项"
    echo "信息：$g 组 $(grep -a 'real-time relay threads' $g.gpu.log 2>/dev/null | tail -n 1 | cut -c1-120)；$(awk '{print "实时上限 " $4}' $g.limits 2>/dev/null | head -n 1)"
    grep -aE "swap rhythm" $g.log 2>/dev/null | awk -v g=$g '{for (i = 1; i <= NF; i++) {if ($i == "rhythm:") f += $(i+1); if ($i == "beat") o += $(i+1)}} END {if (f) printf "信息：%s 组 %d 帧，准时 %.0f%%\n", g, f, o * 100 / f}'
  done
  for g in A B C; do
    grep -a "^m2v-costs.*of all," $g.gpu.log 2>/dev/null | sed 's/.*of all, //' | awk -v g=$g '{p += $1; j += $3} END {if (p) printf "信息：%s 组共 %d 段绘制，合并 %d 段（%.0f%%）\n", g, p, j, j * 100 / p; else printf "信息：%s 组没有合并计数\n", g}'
  done
  grep -aq "^rvg-fuse over" A.gpu.log 2>/dev/null || bad "A.gpu.log 里没有 rvg-fuse 记录，版本或设置不对"
  grep -aq "^rvg-fuse over" B.gpu.log 2>/dev/null && bad "B.gpu.log 里有 rvg-fuse 记录，RVG_FUSE=0 没有生效"
  grep -q "RVG_FUSE" gpuargs.after 2>/dev/null && bad "gpu-host.args 里的 RVG_FUSE 没有删掉"
  n=$(grep -ac "^m2v-passes" D.gpu.log 2>/dev/null); [ "${n:-0}" -ge 50 ] || bad "D.gpu.log 里只有 ${n:-0} 条分段记录，至少要 50 条（S08）"
  grep -q "M2V_TRACE_PASSES" gpuargs.after 2>/dev/null && bad "gpu-host.args 里的 M2V_TRACE_PASSES 没有删掉"
  need ikernel.log 20000 S07; need gpu-host.log 20000 S07; need idroid-boost.log 100 S07
  grep -q "v1.8 启动成功" idroid-boost.log 2>/dev/null || bad "没有启动 v1.8 模块"
  [ -f args.after ] && [ -f gpuargs.after ] || bad "args.after 或 gpuargs.after 缺失"
  grep -q -x frames args.after 2>/dev/null && [ ! -f args.bak ] && bad "ikernel.args 没有还原"
  grep -q -x -e '--no-transition-gate' args.after 2>/dev/null && bad "ikernel.args 没有还原"
  grep -q -x -e '--no-rt' gpuargs.after 2>/dev/null && bad "gpu-host.args 没有还原"
  if [ -f results.tsv ]; then
    for id in S01 S02 S03 S04 S05 S06 S07 S08; do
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
check > check.txt.new 2>&1; mv check.txt.new check.txt; cat check.txt
! grep -q "^结论：不合格" check.txt
