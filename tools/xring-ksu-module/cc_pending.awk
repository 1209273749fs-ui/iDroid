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

# Aggregate complete drawn requests only. Before lock includes scheduling;
# posted-to-notified includes waiting for the host to reacquire its lock.
function stages(op,state, i,k,dt) {
  for(i=1;i<=7;i++) if(t[i]+0<=0 || t[i]+0<t[i-1]+0) { bad_frame++; return }
  # Preserve clock alignment across late-copy and display-wait records.
  # Never add overlapping intervals or infer that they share a producer.
  if (state=="pending" || t[5]-t[0]>=300000000)
    printf "slow_op=%s state=%s swap_us=%.0f start_us=%.0f post_us=%.0f notified_us=%.0f\n",op,state,t[0]/1000,t[1]/1000,t[4]/1000,t[5]/1000
  if (state=="pending") return
  # Classify each slow request separately. Independent maxima can refer
  # to different frames. "Before" includes event waits for separate RPCs.
  if (t[5]-t[0]>=32000000) {
    slow[op]++
    if (2*(t[1]-t[0])>t[5]-t[0]) before[op]++
    else if (2*(t[5]-t[4])>t[5]-t[0]) notify[op]++
    else mixed[op]++
  }
  frames[op]++
  for(i=1;i<=7;i++){
    k=op SUBSEP i
    dt=t[i]-t[i-1]
    total[k]+=dt
    if(dt>peak[k]) peak[k]=dt
  }
}
function summary(op, i,k) {
  if(!frames[op]) return
  if (slow[op]) printf "slow32_op=%s count=%d before_majority=%d notify_majority=%d other=%d\n",op,slow[op],before[op],notify[op],mixed[op]
  split("before_start to_ready to_lock to_post to_notify to_return to_end",names," ")
  for(i=1;i<=7;i++){
    k=op SUBSEP i
    printf "op=%s drawn=%d stage=%s mean_us=%.0f max_us=%.0f\n",op,frames[op],names[i],total[k]/frames[op]/1000,peak[k]/1000
  }
}
/^gpu-host: frame: op=(swap|present) surface=[1-9][0-9]* swap_ns=[1-9][0-9]* wait=[0-9]+:[0-9]+ release=[0-9]+:[0-9]+ seq=[0-9]+ state=(drawn|pending) result=(0|0x[345]) ns=[0-9]+,[0-9]+,[0-9]+,[0-9]+,[0-9]+,[0-9]+,[0-9]+$/ {
  # SwapResult::Copied / Released are 4 / 5. Only present uses IOReturn.
  if (($3=="op=swap") == ($10=="result=0")) next
  if ($3=="op=swap" && (($9=="state=pending") != ($10=="result=0x3"))) next
  split(substr($11,4),t,",")
  t[0]=substr($5,9)+0
  stages(substr($3,4),substr($9,7))
}
END {
  summary("swap")
  summary("present")
  if(bad_frame) printf "bad_frame_clock=%d\n",bad_frame
}
