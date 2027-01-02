# SPDX-License-Identifier: GPL-3.0-or-later
# Whole host log since startup. Adjacent allocation log stamps are context
# only: separate threads can print out of order. Never output a surface id.
function emit(next_us) {
  if (n) printf "budget_ms=%d logged=%d previous_alloc_us=%.0f next_alloc_us=%.0f\n", budget,n,prior,next_us
  n=0
}
BEGIN { last=-1 }
/^gpu-host: late-copy: ns=[0-9]+,[0-9]+$/ {
  split(substr($3,4),c,",")
  if (c[1]+0<=0 || c[2]+0<c[1]+0) { invalid_late++; next }
  printf "expired_us=%.0f late_copy_us=%.0f\n",c[1]/1000,(c[2]-c[1])/1000
}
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
/^gpu-host: display-wait: recovery=[01] budget_ms=[0-9]+ status=-?[0-9]+ ns=[0-9]+,[0-9]+,[0-9]+,[0-9]+$/ {
  split(substr($6,4),t,",")
  start=t[1]+0; locked=t[2]+0; imported=t[3]+0; end=t[4]+0
  ready=imported ? imported : locked
  if (start<=0 || locked<start || ready<locked || end<ready) {bad++; next}
  printf "wait_start_us=%.0f recovery=%d budget_ms=%d status=%d lock_us=%.0f import_us=%.0f after_us=%.0f\n",start/1000,substr($3,10),substr($4,11),substr($5,8),(locked-start)/1000,(ready-locked)/1000,(end-ready)/1000
}
END {
  if (invalid_late) printf "bad_late_clock=%d\n",invalid_late
  if (bad) printf "bad_wait_clock=%d\n",bad
  emit(-1)
  printf "pending_logs=%d possibly_throttled=%d\n", count,(sparse || count>=10)
}
