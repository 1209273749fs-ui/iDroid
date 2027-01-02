# SPDX-License-Identifier: GPL-3.0-or-later
# Replay an uninterrupted single-panel three-pair trace. Only aggregate counters leave the device.
# Batch log order can lag done, so require each touch to agree with adjacent batch counts.
function fail() { invalid=1; exit 1 }
/^touch path:/ {
  if (++n>12 || $4!="panel=1" || $5!="active=1" || $6!="phase=" (n%2?0:2) ||
      $8!="hid=1" || $12!~/^done=[0-9]+$/) fail()
  done=substr($12,6)+0
  if ($3!~/^ms=[0-9]+$/ || done<bound[n-1]) fail()
  bound[n]=done; contact[n]=substr($3,4)+0; floor[n]=count
  next
}
/^frames:/ {
  if ($2!~/^[0-9]+$/ || $2>10000 || $3!="swaps") fail()
  if (!n) { count+=$2; next }
  if (complete) next
  for (j=n;j>0 && !(j in ceiling);j--) ceiling[j]=count+$2
  if (NF!=18+$2 || count+$2<bound[n]) fail()
  for (i=19;i<=NF;i++) {
    sub(/^</,"",$i)
    if ($i!~/^[0-9]+[+][0-9]+$/) fail()
    split($i,t,/[+]/)
    ++count
    queued+=t[1]; shown[count]=queued+t[2]
    if (count-1 in shown && shown[count]<shown[count-1]) fail()
    gap[count]=t[1]+0; delay[count]=t[2]+0
  }
  if (n==12 && count>ceiling[12]) complete=1
}
END {
  if (invalid || n!=12 || count<bound[12] || bound[12]<=bound[1]+1) exit 1
  # Frame batches are global but done is per panel. Find the unique constant
  # offset compatible with every contact falling between two completions.
  if (ceiling[1]-bound[1]>10000) exit 1
  for (offset=0;offset<=ceiling[1]-bound[1];offset++) {
    valid=1; lo=-1e12; hi=1e12
    for (j=1;j<=n;j++) {
      k=bound[j]+offset
      if (k<floor[j] || k>ceiling[j] || !(k+1 in shown)) {valid=0; break}
      if (k in shown && contact[j]-shown[k]<hi) hi=contact[j]-shown[k]
      if (contact[j]-shown[k+1]>lo) lo=contact[j]-shown[k+1]
    }
    if (valid && lo<=hi) {possible++; shift=offset; lower=lo; upper=hi}
  }
  if (possible!=1) exit 1
  # Group by delivery counter between finger downs. Final group ends at
  # release, so never compare it as a full close animation.
  if (segments!="") {
    for (j=1;j<=11;j+=2) {
      stop=(j==11 ? 12 : j+2)
      first=bound[j]+shift+1; last=bound[stop]+shift
      ms=mx=slow=0
      # SwapEnd gaps include idle time. Distinguish consecutive worker
      # completions during contact from intervals spanning the next down.
      held=tail=0
      # An isolated completion may precede the gesture animation. Report
      # the first cluster without treating it as proof of changed pixels.
      cluster_min=cluster_max="NA"
      down_gap="NA"
      # Bounds for first completion after down. It may have been queued
      # earlier, so this is not a measurement of input-to-photon latency.
      next_min=shown[first]+lower-contact[j]
      next_max=shown[first]+upper-contact[j]
      # Negative values mean this completion could have been queued before down.
      queue_min=next_min-delay[first]
      queue_max=next_max-delay[first]
      for (i=first;i<=last;i++) {
        if (!(i in delay)) exit 1
        if (cluster_min=="NA" && i+2<=last && shown[i+2]-shown[i]<=50) {
          cluster_min=shown[i]+lower-contact[j]
          cluster_max=shown[i]+upper-contact[j]
        }
        ms+=delay[i]
        if (delay[i]>mx) mx=delay[i]
        if (i>bound[1]+shift+1 && gap[i]>300) slow++
        if (i-1 in shown) {
          elapsed=shown[i]-shown[i-1]
          if (i==first) down_gap=elapsed
          else if (i<=bound[j+1]+shift) {
            if (elapsed>held) held=elapsed
          } else if (elapsed>tail) tail=elapsed
        }
      }
      size=last-first+1
      printf "gesture=%d start_ms=%.0f end_ms=%.0f frames=%d mean_ms=%s max_ms=%s gaps_gt300=%d partial=%d down_cross_ms=%s held_peak_ms=%d tail_peak_ms=%d held_frames=%d next_min_ms=%.0f next_max_ms=%.0f queued_min_ms=%.0f queued_max_ms=%.0f cluster_min_ms=%s cluster_max_ms=%s\n",(j+1)/2,contact[j]-contact[1],contact[stop]-contact[1],size,(size ? sprintf("%.2f",ms/size) : "NA"),(size ? mx : "NA"),slow,(j==11),down_gap,held,tail,bound[j+1]-bound[j],next_min,next_max,queue_min,queue_max,cluster_min,cluster_max > segments
    }
    close(segments)
  }
  bound[1]+=shift; bound[12]+=shift
  for (i=bound[1]+1;i<=bound[12];i++) {
    if (!(i in delay)) exit 1
    sum+=delay[i]; late+=(delay[i]>17)
    # The worker is serial. From SwapEnd to the previous completion
    # is a lower bound on queue time, not a GPU wait measurement.
    inherited=-1
    if (i-1 in shown) {
      inherited=delay[i-1]-gap[i]
      if (inherited<0) inherited=0
      if (inherited>delay[i]) exit 1
      if (inherited>max_overlap) max_overlap=inherited
      if (i>bound[1]+1 && shown[i]-shown[i-1]>completion_peak)
        completion_peak=shown[i]-shown[i-1]
    }
    if (i==bound[1]+1 || delay[i]>worst) {
      worst=delay[i]
      peak_queue_min=inherited
      peak_remaining_max=(inherited<0 ? -1 : worst-inherited)
    }
    # The first interval crosses the left boundary and can include idle clock ticks.
    if (i==bound[1]+1) continue
    if (gap[i]>peak) peak=gap[i]
    longgap+=(gap[i]>300); mid+=(gap[i]>25 && gap[i]<=300)
  }
  frames=bound[12]-bound[1]
  printf "offset=%d frames=%d late=%d mean_ms=%.2f max_ms=%d gaps26_300=%d gaps_gt300=%d max_gap_ms=%d completion_gap_ms=%d max_overlap_ms=%d peak_queue_min_ms=%d peak_remaining_max_ms=%d\n",shift,frames,late,sum/frames,worst,mid,longgap,peak,completion_peak,max_overlap,peak_queue_min,peak_remaining_max
}
