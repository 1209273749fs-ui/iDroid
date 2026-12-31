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
# am 只用 /dev/null：结果接到管道或文件时，这台手机的 am 会报 Failed transaction，什么也没做
q() { "$@" </dev/null >/dev/null 2>&1; }
left() { for p in $(ls /proc | grep '^[0-9]'); do case "$(readlink /proc/$p/exe 2>/dev/null)" in */libikernel.so*) echo $p; return ;; esac; done; }
q am force-stop $P; n=0
while [ -n "$(left)" ] && [ $n -lt 40 ]; do sleep 1; n=$((n + 1)); done
[ -z "$(left)" ] || { back; echo "停不掉：40 秒后 iOS 还在。什么都没测，把这句话发回"; exit 1; }
q am start -n $P/.MainActivity
echo "等 iOS 进桌面（90 秒），不要碰屏幕"; sleep 90
back  # 只对这一次开机有效
on=""; for p in $(ls /proc | grep '^[0-9]'); do tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null | grep -q 'only Preferences,iconservicesagent' && on=$p && break; done
[ -n "$on" ] || { echo "日志开关没有生效。什么都没测，把这句话发回"; exit 1; }
echo "日志开关已生效"
echo "现在打开 iOS 的“设置”，慢慢滑到最底，再滑回最上，来回两次。共 60 秒"; sleep 60
screencap -p "$D/icon_diag.png" </dev/null 2>/dev/null
echo "把“设置”从多任务里划掉，再打开一次，同样来回滑两次。共 60 秒"; sleep 60
grep -a -iE 'icon|symbol|graphic|glyph|imageservice' "$F/ikernel.log" |
  grep -a -v -iE '@[a-z0-9.-]+\.[a-z]|dsid|appleid|altdsid|token' | cut -c 1-600 | tail -n 6000 > "$O"
n=$(wc -l < "$O"); k=$(grep -a -c -iE 'graphic-icon|iconservices' "$O")
raw=$(grep -a -c 'write fd 2' "$F/ikernel.log")
echo "$n 行，其中图标服务 $k 行；两个程序一共写了 $raw 行" > "$D/icon_diag.count"; cat "$D/icon_diag.count"
# 图标缓存放在哪、多大、什么时候写的（只有文件信息，不读内容）
(cd "$F/root/private/var" && find . \( -ipath '*iconservices*' -o -ipath '*iconscache*' \) -exec ls -ld {} + 2>/dev/null | head -n 600) > "$D/icon_files.txt"
echo "图标缓存文件 $(wc -l < "$D/icon_files.txt") 个" | tee -a "$D/icon_diag.count"
q am force-stop $P
[ "$n" -ge 50 ] && echo "完成：请再普通打开一次 iDroid" || echo "太少：可能没有打开“设置”，请换新目录重做一次"
