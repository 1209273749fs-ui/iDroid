#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v2.0.9.sh 目录。只读。
D=${1:?用法: sh check_v2.0.9.sh 目录}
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
  [ "$swap" = 60 ] || bad "$1 的 swappiness 是 $swap，应为 60"
  held=$(awk '/^Mlocked:/ {print int($2 / 1024)}' $m1)
  [ $on = 0 ] || bad "$1 新回收算法开着（$lru），这一轮应当关着"
  awk -v g=$1 -v held="${held:-0}" 'NR == FNR {v[$1] = $2; next} {d[$1] = $2 - v[$1]} END {printf "信息：%s 回收：自己动手腾内存 %d 次，扫描 %d 万页，文件页丢了又读回 %d，匿名页换回 %d，回收线程用了 %.1f 秒处理器，锁住 %d MiB\n", g, d["allocstall_normal"] + d["allocstall_movable"] + d["allocstall_dma"] + d["allocstall_dma32"], (d["pgscan_kswapd"] + d["pgscan_direct"]) / 10000, d["workingset_refault_file"], d["pswpin"], d["kswapd_ticks"] / 100, held}' $m0 $m1
}
# 滑动时画面停住的次数：两帧之间隔了 14 毫秒以上、25 以上、40 以上
stops() {
  grep -a "^frames: .* swaps in" "$1.log" 2>/dev/null | sed 's/.*); //' | tr ' ' '\n' | tr -d '<' |
    awk -F+ -v g="$1" 'NF == 2 && $1 < 700 {n++; t += $1; if ($1 >= 14) a++; if ($1 >= 25) b++; if ($1 >= 40) c++; if ($1 > m) m = $1}
      END {if (n < 1500) {print "不够 " n + 0; exit} printf "信息：%s 滑动：%d 帧，平均每秒 %.0f 帧；每 10 秒停顿超过 14 毫秒 %.1f 次、25 毫秒 %.1f 次、40 毫秒 %.1f 次，最长 %d 毫秒\n", g, n, n * 1000 / t, a * 10000 / t, b * 10000 / t, c * 10000 / t, m}' > lat.tmp
  grep -q "^信息" lat.tmp || bad "$1.log 里的帧数$(cat lat.tmp)，至少 1500：画面没有真的在滑，或 --log frames 没有生效"
  grep "^信息" lat.tmp; rm -f lat.tmp
}
check() {
  p=$(cat package.txt 2>/dev/null); [ -n "$p" ] && grep -q "$p" boot.txt 2>/dev/null || bad "package.txt 和 boot.txt 的版本数字不一致"
  end=0
  for g in A B C; do
    r=on; [ $g = B ] && r=off
    for n in 3 4 5; do
      s=$(sed -n 1p $g$n.time 2>/dev/null); e=$(sed -n 2p $g$n.time 2>/dev/null)
      least=60; [ $n = 3 ] || least=28
      [ "$((${e:-0} - ${s:-0}))" -ge $least ] || bad "$g$n 只用了 $((${e:-0} - ${s:-0})) 秒，至少 $least 秒"
      [ "${s:-0}" -ge "$end" ] && [ "${s:-0}" -gt 0 ] || bad "$g$n 不在上一段之后"
      end=${e:-0}
      grep -q -x -e frames $g$n.args 2>/dev/null || bad "$g$n.args 里没有 frames"
      for o in --no-frame-cores; do
        if grep -q -x -e $o $g$n.args 2>/dev/null; then x=off; else x=on; fi
        [ $x = $r ] || bad "$g$n 里 $o 这一行不对（这一组应为 $r，看 $g$n.args）"
      done
      [ $n = 3 ] || [ -f $g$n.masks ] || bad "$g$n.masks 缺失"
      need $g$n.log 1000 "$g$n"
    done
    [ -f $g.cores ] || bad "$g.cores 缺失"
    c=$(grep -c "^frame-cores: " $g.cores 2>/dev/null)
    if [ $r = on ]; then
      [ "$(grep -E '^frame-cores: .* app: CPUs 8-9 (of|refused.*asked the helper)' $g.cores 2>/dev/null | cut -d' ' -f3 | sort -u | wc -l)" -ge 2 ] || bad "$g.cores 里用上超大核的软件不到 2 个：模块没有接到请求，或没有升级到 v1.20，把日志发回"
      grep -q '^frame-cores: .* compositor: CPUs 4-9 of' $g.cores 2>/dev/null || bad "$g.cores 里没有合成器：它没有用上新改动，把日志发回"
      for n in 4 5; do
        # 从滑动中到停手，用处理器最多的软件就是正在滑的那个；它当时必须在 8-9
        m=$(awk '$4 != "app:" {next} {split($7, t, "+"); c = t[1] + t[2]} $1 == "during" {u[$3] = c; w[$3] = $5} $1 == "after" && ($3 in u) && c - u[$3] > d {d = c - u[$3]; x = w[$3]} END {print x}' $g$n.masks 2>/dev/null)
        [ "$m" = 8-9 ] || bad "$g$n 滑动时正在用的软件在 ${m:-未知} 号处理器上，应为 8-9（看 $g$n.masks）"
        grep -qE '^frame-cores: .* app: .*no helper' $g.cores && bad "$g.cores 里有 no helper：iDroid 找不到模块，确认模块是 v1.20 并已启动"
        grep -q '^during .* compositor: 4-9 ' $g$n.masks 2>/dev/null || bad "$g$n 滑动时合成器不在 4-9 号处理器上（看 $g$n.masks）"
        echo "信息：$g$n 停手 6 秒后仍限在快核上的线程 $(grep -c '^after .* [84]-9 ' $g$n.masks 2>/dev/null) 个（睡着的线程要等下次醒来才还原，不算错）"
      done
    else [ "${c:-0}" = 0 ] || bad "$g.cores 不该有 frame-cores"; fi
    memory ${g}3 $r
    latency ${g}3 400 0; stops ${g}4; stops ${g}5
  done
  for g in recA recB recDown; do
    [ $g = recDown ] && grep -q '^S05	没测	' results.tsv 2>/dev/null && continue
    need $g/opens.pftrace.gz 1000000 $g; need $g/opens.perf.gz 1000000 $g
  done
  grep -q 'v1.20 启动成功' idroid-boost.log 2>/dev/null || bad "idroid-boost.log 里没有 v1.20 启动成功"
  grep -q '给 iOS 的主线程换处理器：累计 [1-9]' idroid-boost.log 2>/dev/null || bad "模块一次都没有换过处理器"
  echo "信息：$(grep '给 iOS 的主线程换处理器' idroid-boost.log 2>/dev/null | tail -n 1)"
  grep -q '^S06	没测	' results.tsv 2>/dev/null || for f in icons_before.png icons_after.png; do need $f 20000 S06; done
  need lru.txt 1 S01; need exit.txt 20 S08; need ikernel.log 20000 S08; need gpu-host.log 5000 S08; need idroid-boost.log 100 S08; need idroid-thermal.log 100 S08
  for f in args gpuargs; do
    if [ ! -f $f.after ]; then bad "$f.after 缺失"
    elif [ -f $f.bak ]; then cmp -s $f.bak $f.after || bad "$f 没有还原成原样"
    elif [ -s $f.after ]; then bad "$f 原来没有，应当删掉"; fi
  done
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
check 2>&1 | tee check.txt
