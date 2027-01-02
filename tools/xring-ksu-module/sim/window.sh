#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Synthetic single-panel trace: a long idle gap across the third down,
# followed by a delayed second completion while the finger is still down.
set -eu
awkfile="${1:-cc_window.awk}"
tmp=$(mktemp -d)
trap 'rm -f "$tmp/in" "$tmp/out" "$tmp/parts"; rmdir "$tmp"' EXIT
awk 'BEGIN {
  for (i=0;i<12;i++) {
    printf "touch path: ms=%d panel=1 active=1 phase=%d a hid=1 c d e done=%d\n",1000+t,2*(i%2),2*i
    a=(i==4 ? 430 : 20)
    b=(i==4 ? 315 : 20)
    t+=a+b
    printf "frames: 2 swaps"
    for(j=4;j<=18;j++) printf " x"
    printf " %d+5 %d+5\n",a,b
  }
}' > "$tmp/in"
awk -v segments="$tmp/parts" -f "$awkfile" "$tmp/in" > "$tmp/out"
grep -q 'frames=22 .*gaps_gt300=2 max_gap_ms=430' "$tmp/out"
grep -q '^gesture=3 .*down_cross_ms=430 held_peak_ms=315 tail_peak_ms=20 held_frames=2 next_min_ms=410 next_max_ms=430 queued_min_ms=405 queued_max_ms=425' "$tmp/parts"
grep -q '^gesture=6 .*partial=1 ' "$tmp/parts"
if sed 's/430+5 315+5/430+500 315+5/' "$tmp/in" | awk -f "$awkfile"; then exit 1; fi
grep -q '^gesture=3 .*cluster_min_ms=725 cluster_max_ms=745' "$tmp/parts"
grep -q '^gesture=6 .*cluster_min_ms=NA cluster_max_ms=NA' "$tmp/parts"
grep -q 'completion_gap_ms=430 max_overlap_ms=0 peak_queue_min_ms=-1 peak_remaining_max_ms=-1' "$tmp/out"
sed 's/430+5 315+5/430+320 315+15/' "$tmp/in" | awk -f "$awkfile" > "$tmp/out"
grep -q 'completion_gap_ms=745 max_overlap_ms=5 peak_queue_min_ms=0 peak_remaining_max_ms=320' "$tmp/out"
# Last complete pair: the peak inherits 10ms, with at most 11ms left.
sed '22s/20+5 20+5/20+20 10+21/;24s/20+5 20+5/30+5 20+5/' "$tmp/in" |
  awk -f "$awkfile" > "$tmp/out"
grep -q 'max_overlap_ms=10 peak_queue_min_ms=10 peak_remaining_max_ms=11' "$tmp/out"
echo window-PASS
