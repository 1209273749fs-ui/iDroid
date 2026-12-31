#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 交结果之前运行：sh check_v2.1.0.sh 目录。只读。
D=${1:?用法: sh check_v2.1.0.sh 目录}
cd "$D" || exit 1
BAD=0; SKIP=0
bad() { echo "不合格：$*"; BAD=$((BAD + 1)); }
size() { [ -f "$1" ] && wc -c < "$1" | tr -d ' ' || echo 0; }
need() { n=$(size "$1"); [ "$n" -ge "$2" ] || bad "$1 缺失或太小（$n 字节，至少 $2）：$3"; }
skipped() { [ "$(awk -F'\t' -v id="$1" '$1 == id {l = $2} END {print l}' results.tsv 2>/dev/null)" = 没测 ]; }
mode() {
  [ -f "$1.mode" ] || { bad "$1.mode 缺失"; return; }
  grep -q "^结果 $2 合格" "$1.mode" || bad "$1：$(grep '^结果' "$1.mode" || echo 没有做完)"
  grep -E '^(刚离开|放慢后|回来头|提示)' "$1.mode" | sed "s/^/信息：$1 /"
}
check() {
  p=$(cat package.txt 2>/dev/null); [ -n "$p" ] && grep -q "$p" boot.txt 2>/dev/null || bad "package.txt 和 boot.txt 的版本数字不一致"
  grep -q 'v1.23 启动成功' idroid-boost.log 2>/dev/null || bad "idroid-boost.log 里没有 v1.23 启动成功"
  grep -q 'iOS 有了自己的进程组' idroid-boost.log 2>/dev/null || bad "iOS 没有自己的进程组"
  skipped S02 || { need icons_before.png 20000 S01; need icons_after.png 20000 S02; }
  skipped S03 || { mode K1 kill; mode K2 kill; for f in K1.3.png K2.3.png; do need $f 5000 S03; done
    grep -q 'iDroid 应用回来了' K1.mode 2>/dev/null || bad "K1 的模块日志里没有“应用回来了”"; }
  skipped S04 || { mode W1 away
    grep -q '回到安卓后 iOS 放慢' W1.mode 2>/dev/null || echo "异常：离开后没有放慢（$(grep -m1 不会放慢 idroid-boost.log 2>/dev/null)）"
    s=$(sed -n 's/^== .*uptime //p' W1.mode 2>/dev/null | head -n 1); e=$(sed -n 's/^== .*uptime //p' W1.mode 2>/dev/null | tail -n 1)
    [ $((${e:-0} - ${s:-0})) -ge 350 ] || bad "W1 只有 $((${e:-0} - ${s:-0})) 秒，至少 350"; }
  skipped S05 || { mode X1 stop; mode X2 again; }
  skipped S06 || { n=$(grep -c '^touch: ' touch.txt 2>/dev/null); [ "${n:-0}" -ge 30 ] || bad "touch.txt 只有 ${n:-0} 行，至少 30"
    for k in 'at rest' 'on a moving picture'; do echo "信息：按下 $k $(grep -c "down $k" touch.txt 2>/dev/null) 次"; done; }
  need session.log 40 S08; need exit.txt 20 S08; need ikernel.log 20000 S08; need gpu-host.log 1000 S08; need idroid-thermal.log 100 S08
  echo "信息：session.log 记录了开机 $(grep -c '	boot' session.log 2>/dev/null) 次，接上 $(grep -c '	reattached' session.log 2>/dev/null) 次"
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
