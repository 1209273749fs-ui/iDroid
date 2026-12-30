#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 只读：账号插件是哪一版、后台在不在、有没有就绪。只留下面列出的字段，
# 不会写出账号、密码、设备编号。要用普通终端运行，不要加 su：
#   sh account_state.sh > account.txt
KEYS='apple_auth_version|provisioned|store_provisioned|configurator_authenticated|authenticated|gsa_hits|store_hits|md_hits|kbsync_hits|sap_hits|available|sessions|handshakes'
for u in 6969/health 6969/v1/configurator/status 6968/health 19836/health; do
  echo "== $u"
  t=$(curl -s -m 8 "http://127.0.0.1:$u") || { echo "连不上"; continue; }
  printf %s "$t" | tr ',{}' '\n\n\n' | grep -oE "\"($KEYS)\" *: *(true|false|[0-9]+|\"[0-9.]+\")" || echo "有回应，但没有认识的字段"
done
