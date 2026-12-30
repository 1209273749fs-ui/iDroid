#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v2.0.2.sh 目录。只读。
D=${1:?用法: sh check_v2.0.2.sh 目录}
cd "$D" || exit 1
BAD=0; SKIP=0
bad() { echo "不合格：$*"; BAD=$((BAD + 1)); }
size() { [ -f "$1" ] && wc -c < "$1" | tr -d ' ' || echo 0; }
need() { n=$(size "$1"); [ "$n" -ge "$2" ] || bad "$1 缺失或太小（$n 字节，至少 $2）：$3"; }
check() {
  p=$(cat package.txt 2>/dev/null); [ -n "$p" ] && grep -q "$p" boot.txt 2>/dev/null || bad "package.txt 和 boot.txt 的版本数字不一致"
  end=0
  for g in A B C; do
    s=$(sed -n 1p $g.time 2>/dev/null); e=$(sed -n 2p $g.time 2>/dev/null)
    [ "$((${e:-0} - ${s:-0}))" -ge 125 ] || bad "$g 组只用了 $((${e:-0} - ${s:-0})) 秒，20 次开关至少要 125 秒"
    [ "${s:-0}" -gt "$end" ] || bad "$g 组不在上一组之后"
    end=${e:-0}
    w=0; [ $g = B ] && w=1
    [ "$(grep -c -x -e 'M2V_COMPRESS_COLORS=0' $g.gpuargs 2>/dev/null)" = $w ] || bad "$g.gpuargs 里的压缩开关不对，应有 $w 行 M2V_COMPRESS_COLORS=0"
    grep -q -x -e frames $g.args 2>/dev/null || bad "$g.args 里没有 frames"
    [ "$(cat $g.floor 2>/dev/null)" = on ] || bad "$g 组的提速开关不对，应为 on"
    grep -a "^frames: .* swaps in" $g.log 2>/dev/null | sed 's/.*); //' | tr ' ' '\n' | tr -d '<' |
      awk -F+ 'NF == 2 && $1 < 34 {print $2 + 0}' | sort -n |
      awk -v g=$g '{v[NR] = $1} END {if (NR < 500) {print "不够"; exit} printf "信息：%s 组每帧延迟（%d 帧）：一半在 %d 毫秒内，四分之三在 %d 内，九成在 %d 内，最差 1%% 是 %d\n", g, NR, v[int(NR * .5)], v[int(NR * .75)], v[int(NR * .9)], v[int(NR * .99)]}' > lat.tmp
    grep -q "^信息" lat.tmp || bad "$g.log 里动画帧数不够 500：开关次数不够，或 --log frames 没有生效"
    grep "^信息" lat.tmp; rm -f lat.tmp
    grep -a "^m2v-costs" $g.gpu.log 2>/dev/null | tr '[' '\n' | sed -n 's/^R2007x2853 BGRA8Unorm \([^:]*\): \([0-9]*\), \([0-9.]*\) ms.*/\2 \3 \1/p' |
      awk -v g=$g '{k = $3; for (i = 4; i <= NF; i++) k = k " " $i; n[k] += $1; t[k] += $2} END {for (k in n) printf "信息：%s 组整屏画布 %s：%d 段，平均 %d 微秒\n", g, k, n[k], 1000 * t[k] / n[k]}' > cost.tmp
    [ -s cost.tmp ] || bad "$g.gpu.log 里没有整屏画布的 m2v-costs 记录"
    sort cost.tmp; rm -f cost.tmp
    need $g.log 1000 "$g 组"; need $g.gpu.log 5000 "$g 组"; need $g.mp4 5000000 "$g 组录屏"
    n=$(grep -c . $g.clocks 2>/dev/null); [ "${n:-0}" -ge 100 ] || bad "$g.clocks 只有 ${n:-0} 行，至少 100 行"
    awk -v g=$g 'NR > 1 && $2 >= 700 {n++; c += $2} END {if (n) printf "信息：%s 组显卡忙时核心平均 %d MHz\n", g, c / n}' $g.clocks 2>/dev/null
  done
  [ "$(grep -c '^done: 36 cases' gpu_cost2.txt 2>/dev/null)" = 3 ] && ! grep -q '^FAILED' gpu_cost2.txt || bad "gpu_cost2.txt 没有完整跑完三遍"
  grep '^compression of' gpu_cost2.txt 2>/dev/null | sort -u | sed 's/^/信息：/'
  grep -q -x -e 'M2V_TRACE_PASSES=4' D.gpuargs 2>/dev/null || bad "D.gpuargs 里没有 M2V_TRACE_PASSES=4"
  for m in photos appstore pages scroll switcher control notify idle end; do
    [ "$(grep -c " $m\$" D.marks 2>/dev/null)" = 1 ] || bad "D.marks 里 $m 应当正好一行"
  done
  gzip -dc D.gpu.log.gz 2>/dev/null > trace.tmp
  n=$(grep -ac '^m2v-passes' trace.tmp); [ "${n:-0}" -ge 200 ] || bad "D.gpu.log.gz 只有 ${n:-0} 条分段记录，至少 200 条"
  grep -a '^m2v-passes' trace.tmp | grep -q '{' || bad "分段记录里没有绘制内容，装的不是最新的 v2.0.2"
  awk 'NR == FNR {at[NR] = $1; name[NR] = $3; all = NR; next}
       /^m2v-passes/ {for (i = all; i > 0 && at[i] >= FNR; i--); if (i) n[i]++}
       END {for (i = 1; i < all; i++) printf "信息：分段 %s：%d 条\n", name[i], n[i]}' D.marks trace.tmp 2>/dev/null
  rm -f trace.tmp
  need recC/opens.pftrace.gz 1000000 S09; need recC/opens.perf.gz 1000000 S09
  [ "$(grep -c . idle.clocks 2>/dev/null)" -ge 300 ] || bad "idle.clocks 不足 300 行，静置没有录满 60 秒"
  [ "$(grep -c . mem.tsv 2>/dev/null)" -ge 8 ] || bad "mem.tsv 不足 8 行"
  need ikernel.log 20000 S07; need gpu-host.log 5000 S07; need idroid-boost.log 100 S07; need idroid-thermal.log 100 S07
  [ -e /data/adb/idroid-no-gpu-floor ] && bad "/data/adb/idroid-no-gpu-floor 没有删掉"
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
