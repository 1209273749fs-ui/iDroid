#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 检查补充诊断的文件齐不齐：sh check_diag.sh 目录
cd "${1:?用法: sh check_diag.sh 目录}" || exit 1
n=0; bad() { echo "不合格：$*"; n=$((n + 1)); }
size() { [ "$(wc -c < "$1" 2>/dev/null || echo 0)" -ge "$2" ] || bad "$1 缺失或太小"; }
size cores.txt 1500; grep -q '^完成' cores.txt 2>/dev/null || bad "cores.txt 没有做完"
for w in 软件主线程 软件工作线程 桌面主线程; do grep -q "^== $w" cores.txt 2>/dev/null || bad "cores.txt 里没有$w"; done
size ikernel.log 20000; size gpu-host.log 1000; size settings.png 20000
for s in S01 S02 S03 S04; do grep -q "^$s	" results.tsv 2>/dev/null || bad "$s 没有记录"; done
for p in S03:recDown S04:recCC; do
  s=${p%%:*}; r=${p#*:}; grep "^$s	" results.tsv 2>/dev/null | tail -n 1 | grep -q '	没测	' && { echo "信息：$s 写明没测"; continue; }
  size $r/opens.pftrace.gz 300000; size $r/opens.perf.gz 300000
done
[ $n = 0 ] && echo "结论：合格，可以交。" || echo "结论：不合格，$n 个问题。补做后再检查，不要改文件凑数。"
