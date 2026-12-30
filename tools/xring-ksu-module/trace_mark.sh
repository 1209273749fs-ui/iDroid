#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 录显卡分段时，在每个动作开始前记一下它从 gpu-host.log 的第几行开始：
#   sh trace_mark.sh 目录 动作名        全部做完后动作名写 end，日志会一起取走
L=/data/data/dev.idroid.panel/files/duo/gpu-host.log
D=$1; N=$2
[ -n "$N" ] && [ -d "$D" ] && [ -f "$L" ] || { echo '用法: sh trace_mark.sh 目录 动作名|end'; exit 1; }
# The last pictures of the action before are still to be told of.
sleep 1
echo "$(wc -l < "$L" | tr -d ' ') $(cut -d' ' -f1 /proc/uptime) $N" >> "$D/D.marks"
[ "$N" = end ] && gzip -c "$L" > "$D/D.gpu.log.gz"
echo "已记：$N，现在有 $(grep -ac '^m2v-passes' "$L") 条分段记录"
