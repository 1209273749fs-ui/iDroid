#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v2.0.1c.sh 目录。只读。
D=${1:?用法: sh check_v2.0.1c.sh 目录}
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
    w=on; case $g in B) t=0 ;; *) t=max ;; esac
    [ "$(cat $g.top 2>/dev/null)" = $t ] || bad "$g 组的公共时钟设置不对，应为 $t"
    [ "$(cat $g.floor 2>/dev/null)" = $w ] || bad "$g 组的提速开关不对，应为 $w"
    m=$(awk 'NR == 1 {a = $1} END {print $1 - a}' $g.count 2>/dev/null)
    [ "$(wc -l < $g.count 2>/dev/null | tr -d ' ')" = 2 ] || bad "$g.count 应当有两行"
    echo "信息：$g 组期间提速 ${m:-0} 次"
    [ "${m:-0}" -ge 8 ] || bad "$g 组提速只有 ${m:-0} 次，提速没有生效或中途重启过模块"
    grep -a "^frames: .* swaps in" $g.log 2>/dev/null | sed 's/.*); //' | tr ' ' '\n' | tr -d '<' |
      awk -F+ 'NF == 2 && $1 < 34 {print $2 + 0}' | sort -n |
      awk -v g=$g '{v[NR] = $1} END {if (NR < 300) {print "不够"; exit} printf "信息：%s 组每帧延迟（%d 帧）：一半在 %d 毫秒内，四分之三在 %d 内，九成在 %d 内，最差 1%% 是 %d\n", g, NR, v[int(NR * .5)], v[int(NR * .75)], v[int(NR * .9)], v[int(NR * .99)]}' > lat.tmp
    grep -q "^不够" lat.tmp && bad "$g.log 里动画帧数不够 300：开关次数不够，或 --log frames 没有生效"
    grep "^信息" lat.tmp; rm -f lat.tmp
  done
  for g in A B C; do
    need $g.log 1000 "$g 组"; need $g.gpu.log 5000 "$g 组"
    need rec$g/opens.pftrace.gz 1000000 "$g 组录制第 1 段"; need rec$g/opens.perf.gz 1000000 "$g 组录制第 2 段"
    n=$(grep -c . $g.clocks 2>/dev/null); [ "${n:-0}" -ge 100 ] || bad "$g.clocks 只有 ${n:-0} 行，至少 100 行"
    awk -v g=$g 'NR > 1 {if ($2 > m) m = $2; if ($3 > f) f = $3; if ($2 >= 700) {n++; c += $2; t += $4; d += $5}} END {if (n) printf "信息：%s 组显卡忙时平均：核心 %d MHz，公共时钟 %d，内存 %d；核心下限最高到过 %d\n", g, c / n, t / n, d / n, f}' $g.clocks 2>/dev/null
  done
  awk 'NR > 1 && $3 >= 1500 && $4 >= 1300 {n++} END {exit n < 20}' A.clocks 2>/dev/null || bad "A 组的两个时钟没有真的被顶住"
  awk 'NR > 1 && $4 >= 1300 {n++} END {exit n > 20}' B.clocks 2>/dev/null || bad "B 组的公共时钟不应该抬高"
  [ "$(grep -c '^[1-6] ' scroll.txt 2>/dev/null)" = 6 ] || bad "scroll.txt 不足 6 段"
  for n in 1 2 3 4 5 6; do
    t=$(awk -v n=$n '$1 == n {print $2}' scroll.txt 2>/dev/null)
    grep -a "^gpu-host: gpu work:" scroll$n.gpu.log 2>/dev/null | awk '{f += $4; s += $4 * $6} END {if (f) printf "%d %.1f", f, s / f; else print "0 0"}' > w.tmp
    read -r f w < w.tmp; rm -f w.tmp
    k=$(awk 'NR > 1 {n++; t += $4} END {if (n) printf "%d", t / n}' scroll$n.clocks 2>/dev/null)
    echo "信息：滑动第 $n 段（下限 ${t:-?}）：$f 帧，每帧显卡 $w 毫秒，公共时钟平均 ${k:-?} MHz"
    [ "${f:-0}" -ge 300 ] || bad "滑动第 $n 段只有 ${f:-0} 帧，页面没有在滚动"
  done
  grep -c "v1.11 启动成功" idroid-boost.log 2>/dev/null | awk '{print "信息：日志里模块启动过 " $1 " 次（准备时那 1 次除外都要说明原因）"}'
  need ikernel.log 20000 S07; need gpu-host.log 20000 S07; need idroid-boost.log 100 S07; need idroid-thermal.log 100 S07
  [ -e /data/adb/idroid-no-gpu-floor ] && bad "/data/adb/idroid-no-gpu-floor 没有删掉"
  [ -e /data/adb/idroid-gpu-top ] && bad "/data/adb/idroid-gpu-top 没有删掉"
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
