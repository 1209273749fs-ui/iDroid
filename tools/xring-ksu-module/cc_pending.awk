# SPDX-License-Identifier: GPL-3.0-or-later
# Whole host log since startup. Adjacent allocation log stamps are context
# only: separate threads can print out of order. Never output a surface id.
function emit(next_us) {
  if (n) printf "budget_ms=%d logged=%d previous_alloc_us=%.0f next_alloc_us=%.0f\n", budget,n,prior,next_us
  n=0
}
BEGIN { last=-1 }
/^m2v-alloc [0-9]+ [0-9]+ [0-9]+ [0-9]+ [012]$/ {
  last=$3+0
  emit(last)
}
/^gpu-host: the display: no copy of surface [0-9]+'s present after [0-9]+ ms \([0-9]+ so far\)$/ {
  if (n && budget!=$11+0) emit(-1)
  prior=last
  budget=$11+0
  serial=substr($13,2)+0
  if (serial!=count+1) sparse=1
  n++; count++
}
END {
  emit(-1)
  printf "pending_logs=%d possibly_throttled=%d\n", count,(sparse || count>=10)
}
