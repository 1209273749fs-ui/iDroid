#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v106.sh 目录
# 只读；检查该交的原始文件齐不齐、次数和时间够不够、每一项有没有单独记录。
D=${1:?用法: sh check_v106.sh 目录}
cd "$D" || exit 1
BAD=0; SKIP=0
bad() { echo "不合格：$*"; BAD=$((BAD + 1)); }
size() { [ -f "$1" ] && wc -c < "$1" | tr -d ' ' || echo 0; }
need() { n=$(size "$1"); [ "$n" -ge "$2" ] || bad "$1 缺失或太小（$n 字节，至少 $2）：$3"; }

check() {
  need version.txt 20 "第 S01 步"
  need ikernel.log 20000 "第 S08 步"
  need gpu-host.log 20000 "第 S08 步"
  need cpus.txt 500 "第 S10 步"
  need threads.txt 100 "第 S10 步"
  need reclaim.txt 30 "第 S10 步"
  need idroid-boost.log 20 "第 S02 步"
  need top_idle.txt 200 "第 S07 步"
  need counts.txt 20 "第 S08 步"
  need account.txt 60 "第 S11 步"
  need account_history.md 20 "第 S11 步"
  [ -f plugin.txt ] || bad "plugin.txt 缺失：第 S11 步（没查到也要有空文件）"
  need ikernel2.log 20000 "第 C20 项"
  need services.txt 10 "第 C20 项"
  [ -f kills.txt ] || bad "kills.txt 缺失（内容可以是空的，但文件要有）"
  need rec106/cpu.txt 5000 "第 S09 步第 2 段"
  need rec106/opens.perf.gz 1000000 "第 S09 步第 2 段"
  need rec106/opens.pftrace.gz 1000000 "第 S09 步第 1 段"

  if [ -f version.txt ]; then
    awk -F= '/^boot=/ {b = $2} /^package=/ {p = $2} END {exit !(b != "" && b == p)}' version.txt ||
      bad "version.txt 里 boot 和 package 两个数字不一样或缺失：跑的可能不是 v106"
  fi
  grep -aq "used-most=" gpu-host.log 2>/dev/null || bad "gpu-host.log 里没有 used-most：不是 v106 的日志，或没有真正打开过应用"

  # 编号 名称 点开毫秒 回桌面毫秒
  if [ -f timestamps.txt ]; then
    awk '$1 ~ /^[0-9]+$/ && NF >= 4 {
           n++; stay = $4 - $3
           if (stay < 3500 || stay > 15000) {print "不合格：timestamps.txt 第 " $1 " 次在应用里停了 " stay " 毫秒，应约 4000"; e++}
           if (n > 1 && $3 - last < 4000) {print "不合格：timestamps.txt 第 " $1 " 次离上次回桌面只有 " $3 - last " 毫秒，应约 5000"; e++}
           last = $4; seen[$2]++ }
         END { if (n != 12) {print "不合格：timestamps.txt 有 " n + 0 " 次，应为 12 次"; e++}
               for (k in seen) if (seen[k] != 6) {print "不合格：" k " 开了 " seen[k] " 次，应为 6 次"; e++}
               exit e > 0 }' timestamps.txt || BAD=$((BAD + 1))
  else bad "timestamps.txt 缺失：第 S04 步"; fi
  if [ -f timestamps_more.txt ]; then
    awk '$1 ~ /^[0-9]+$/ && NF >= 3 {n++; if ($3 - $2 < 3500) {print "不合格：timestamps_more.txt 第 " $1 " 个只停了 " $3 - $2 " 毫秒"; e++}}
         END {if (n < 6) {print "不合格：timestamps_more.txt 有 " n + 0 " 个应用，应为 6 个"; e++}; exit e > 0}' timestamps_more.txt || BAD=$((BAD + 1))
  else bad "timestamps_more.txt 缺失：第 S06 步"; fi
  # 名称 开始毫秒 结束毫秒
  if [ -f timestamps_swipe.txt ]; then
    for w in "before 20" "after 20" "swipe23 30" "swipe34 30" "photos 20"; do
      set -- $w
      awk -v k="$1" -v s="$2" '$1 == k {ok = 1; if ($3 - $2 < s * 950) {print "不合格：滑动 " k " 只有 " $3 - $2 " 毫秒，应为 " s " 秒"; e = 1}}
           END {if (!ok) {print "不合格：timestamps_swipe.txt 没有 " k; e = 1}; exit e}' timestamps_swipe.txt || BAD=$((BAD + 1))
    done
  else bad "timestamps_swipe.txt 缺失"; fi
  if [ -f gpumem.tsv ]; then
    awk 'NR > 1 && $1 > 0 {n++; if (n == 1) a = $1; b = $1; if ($2 == "-") miss++; if (low == "" || $4 < low) low = $4}
         END {printf "信息：内存采样 %d 次，跨 %d 秒，最低可用 %d MB\n", n, b - a, low / 1024
              if (b - a < 300 || n < 50) {print "不合格：gpumem.tsv 要覆盖 S03 到 S07 全程（至少 300 秒、50 次）"; e = 1}
              if (miss > n / 5) {print "不合格：gpumem.tsv 里 " miss " 次没有采到显卡进程"; e = 1}
              exit e}' gpumem.tsv || BAD=$((BAD + 1))
  else bad "gpumem.tsv 缺失"; fi

  # 每一项都要有记录，而且不能是一口气补出来的
  if [ -f results.tsv ]; then
    for id in S01 S02 S03 S04 S05 S06 S07 S08 S09 S10 S11 C01 C02 C03 C04 C05 C06 C07 C08 C09 C10 C11 C12 C13 C14 C15 C16 C17 C18 C19 C20; do
      line=$(awk -F'\t' -v id="$id" '$1 == id {l = $0} END {print l}' results.tsv)
      if [ -z "$line" ]; then bad "$id 没有记录"
      else case "$line" in *"	没测	"*) echo "没测：$id $(printf %s "$line" | cut -f5)"; SKIP=$((SKIP + 1)) ;; esac; fi
    done
    awk -F'\t' '$2 != "没测" && $1 ~ /^C/ { if (last != "" && $3 - last < 5) {print "不合格：" $1 " 离上一项只有 " $3 - last " 秒，像是一起补写的，请重做这一项"; e = 1}; last = $3 } END {exit e}' results.tsv || BAD=$((BAD + 1))
    awk -F'\t' '$1 ~ /^C/ && $2 != "没测" { if (t[$5]++) {print "不合格：" $1 " 的说明和别的项一字不差"; e = 1} } END {exit e}' results.tsv || BAD=$((BAD + 1))
    awk -F'\t' '$2 == "异常" {print "异常：" $1 " " $5}' results.tsv
  else bad "results.tsv 缺失：每做完一项要运行 step.sh"; fi

  if [ "$BAD" -gt 0 ]; then echo "结论：不合格，$BAD 类问题。补做对应步骤后再检查，不要改文件凑数。"
  elif [ "$SKIP" -gt 0 ]; then echo "结论：文件合格，但有 $SKIP 项没测，不能写“全部通过”。"
  else echo "结论：合格，可以交。"; fi
}
check > check.txt.new 2>&1
mv check.txt.new check.txt
cat check.txt
grep -q "^结论：不合格" check.txt && exit 1
exit 0
