#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 测试时每做完一项就记一行（时间由手机自己写，不用手填）：
#   sh step.sh 目录 编号 正常|异常|没测 "看到了什么 / 没测的原因"
D=$1; ID=$2; R=$3; NOTE=$4
[ -n "$NOTE" ] && [ -d "$D" ] || { echo '用法: sh step.sh 目录 编号 正常|异常|没测 "看到了什么"'; exit 1; }
case "$ID" in S[0-9][0-9]|C[0-9][0-9]) ;; *) echo "编号不对：$ID（S01–S11、C01–C20）"; exit 1 ;; esac
case "$R" in 正常|异常|没测) ;; *) echo "结果只能是 正常、异常、没测"; exit 1 ;; esac
[ "$(printf %s "$NOTE" | wc -c)" -ge 24 ] || { echo "写具体一点：做了什么、看到了什么（至少 8 个字）"; exit 1; }
NOTE=$(printf %s "$NOTE" | tr '\t\n' '  ')
printf '%s\t%s\t%s\t%s\t%s\n' "$ID" "$R" "$(cut -d. -f1 /proc/uptime)" "$(date '+%m-%d %H:%M:%S')" "$NOTE" >> "$D/results.tsv"
echo "已记：$ID $R"
