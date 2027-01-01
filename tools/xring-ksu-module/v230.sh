#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 与 v226.sh 放在同一个目录。使用前按 V2.3.0_TASKS.md 核对安装包。
case "$1" in
  open) case "$2" in 单层|默认|4层转) ;; *) echo "open 后面写 默认、单层 或 4层转"; exit 1;; esac
        case "$3" in ''|trace) ;; *) echo "第三个参数只能是 trace"; exit 1;; esac;;
  ready|hold|see|mark|events|push|memory|end) ;;
  *) echo "ready | open 默认、单层或4层转 [trace] | hold/see/mark/events 名字 | push | memory | end"; exit 1;;
esac
. "$(dirname "$0")/v226.sh"
