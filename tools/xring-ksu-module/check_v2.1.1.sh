#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 检查 v2.1.1 的测试有没有做全：sh check_v2.1.1.sh 目录
D=$1; bad=0
[ -d "$D" ] || { echo '用法: sh check_v2.1.1.sh 目录'; exit 1; }
no() { echo "缺：$1"; bad=$((bad + 1)); }
[ -s "$D/package.txt" ] && [ "$(cat "$D/package.txt")" = "$(cat "$D/boot.txt" 2>/dev/null)" ] || no "S01 版本号不一致或没有"
for g in A1:45 A2:60 A3:60 A4:90 A5:90 A6:45 A7:90 B5:90 B4:90 C4:90 C7:90; do
  n=${g%:*}; t=${g#*:}
  for x in power cpu freq sum; do [ -s "$D/$n.$x" ] || no "$n 的 .$x"; done
  k=$(wc -l < "$D/$n.power" 2>/dev/null || echo 0); [ "${k:-0}" -ge $((t * 6 / 10)) ] || no "$n 采样只有 ${k:-0} 行，时间不够"
done
grep -q 'Android .* decoder' "$D/A5.video" 2>/dev/null || echo "注意：A5 没看到接上硬件解码的记录（不算没做，请原样发回）"
[ -s "$D/left.txt" ] && no "S06 有开关没还原：$(cat "$D/left.txt")"
k=$(awk -F '\t' 'NF >= 3 && $2 + 0 >= 5' "$D/back.tsv" 2>/dev/null | wc -l)
[ "$k" -ge 10 ] || no "S05 back.tsv 应有 10 行、每行至少划 5 次，只有 $k 行合格"
[ -f "$D/back.log" ] && [ -s "$D/nav.txt" ] || no "S05 的 back.log 或 nav.txt"
for s in S01 S02 S03 S04 S05 S06; do grep -q "$s" "$D/results.tsv" 2>/dev/null || no "$s 的 step 记录"; done
for f in ikernel.log gpu-host.log; do [ -s "$D/$f" ] || no "$f"; done
[ $bad = 0 ] && echo "通过：全部做完" || { echo "还差 $bad 项，补做后再检查"; exit 1; }
