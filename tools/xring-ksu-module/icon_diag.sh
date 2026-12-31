#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 设置里 4 个空白图标：记下“设置”和图标服务自己写的日志。只读，只留和图标有关的行。
#   sh icon_diag.sh 目录
D=$1; P=dev.idroid.panel; F=/data/data/$P/files/duo; A=$F/ikernel.args; O="$D/icon_diag.txt"
[ -d "$D" ] || { echo '用法: sh icon_diag.sh 目录'; exit 1; }
[ -e "$D/args.icon" ] || [ -e "$D/args.none" ] && { echo "这个目录已经用过，换一个新目录"; exit 1; }
if [ -f "$A" ]; then cp -p "$A" "$D/args.icon"; else : > "$D/args.none"; fi
back() { if [ -f "$D/args.icon" ]; then cat "$D/args.icon" > "$A"; else rm -f "$A"; fi; }
trap 'back; exit 1' INT TERM HUP
printf '\n%s\n' --log trap --only Preferences,iconservicesagent --guest-env OS_ACTIVITY_DT_MODE=1 >> "$A"; chmod 644 "$A"
am force-stop $P; sleep 15
monkey -p $P -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
echo "等 iOS 进桌面（90 秒），不要碰屏幕"; sleep 90
back  # 只对这一次开机有效
echo "现在打开 iOS 的“设置”，慢慢滑到最底，再滑回最上，来回两次。共 60 秒"; sleep 60
screencap -p "$D/icon_diag.png"
echo "把“设置”从多任务里划掉，再打开一次，同样来回滑两次。共 60 秒"; sleep 60
grep -a -iE 'icon|symbol|graphic|glyph|imageservice' "$F/ikernel.log" |
  grep -a -v -iE '@[a-z0-9.-]+\.[a-z]|dsid|appleid|altdsid|token' | cut -c 1-600 | tail -n 6000 > "$O"
n=$(wc -l < "$O"); k=$(grep -a -c -iE 'graphic-icon|iconservices' "$O")
{ echo "$n 行，其中图标服务 $k 行"; am force-stop $P; } | tee "$D/icon_diag.count"
[ "$n" -ge 50 ] && echo "完成：请再普通打开一次 iDroid" || echo "太少：可能没有打开“设置”，请换新目录重做一次"
