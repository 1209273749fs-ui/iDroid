#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
actual=$(awk -f "${1:-cc_pending.awk}" <<'EOF'
m2v-alloc 0 123 1 100 0
gpu-host: the display: no copy of surface 777's present after 1050 ms (1 so far)
gpu-host: the display: no copy of surface 777's present after 1050 ms (2 so far)
gpu-host: the display: no copy of surface 777's present after 50 ms (3 so far) SECRET
m2v-alloc 1 456 2 100 2
gpu-host: the display: no copy of surface 888's present after 50 ms (256 so far)
gpu-host: display-wait: recovery=1 budget_ms=1000 status=-3 ns=1000000,1010000,1020000,1040000
gpu-host: display-wait: recovery=0 budget_ms=50 status=0 ns=2000000,2010000,0,2030000
gpu-host: display-wait: recovery=0 budget_ms=50 status=0 ns=2000000,1000000,0,2030000
gpu-host: late-copy: ns=4000000,9000000
gpu-host: late-copy: ns=4000000,3000000
gpu-host: late-copy: ns=4000000,9000000 SECRET
EOF
)
[ "$actual" = "budget_ms=1050 logged=2 previous_alloc_us=123 next_alloc_us=456
wait_start_us=1000 recovery=1 budget_ms=1000 status=-3 lock_us=10 import_us=10 after_us=20
wait_start_us=2000 recovery=0 budget_ms=50 status=0 lock_us=10 import_us=0 after_us=20
expired_us=4000 late_copy_us=5000
bad_late_clock=1
bad_wait_clock=1
budget_ms=50 logged=1 previous_alloc_us=456 next_alloc_us=-1
pending_logs=3 possibly_throttled=1" ]
echo pending-PASS

frame='gpu-host: frame: op=swap surface=777 swap_ns=1000000 wait=0:0 release=0:0 seq=8 state=drawn result=0x5 ns='
good=1010000,1020000,1030000,1040000,1090000,1100000,1110000
actual=$(awk -f "${1:-cc_pending.awk}" <<EOF
$frame$good
${frame}1010000,1020000,1030000,1040000,1050000,1100000,1110000
${frame}1,2,3,4,5,6,7
$frame$good SECRET
EOF
)
[ "$(echo "$actual" | grep -c '^op=swap drawn=2 ')" = 7 ]
echo "$actual" | grep -qx 'op=swap drawn=2 stage=to_notify mean_us=30 max_us=50'
echo "$actual" | grep -qx 'bad_frame_clock=1'
echo stages-PASS
# Same timestamp layout, different result namespaces.
actual=$(
  for pair in swap:0 swap:0x4 swap:0x5 swap:0x3 present:0 present:0x5; do
    echo "$frame$good" | sed "s/op=swap/op=${pair%:*}/;s/result=0x5/result=${pair#*:}/"
  done | awk -f "${1:-cc_pending.awk}"
)
echo "$actual" | grep -qx 'op=swap drawn=2 stage=to_notify mean_us=50 max_us=50'
echo "$actual" | grep -qx 'op=present drawn=1 stage=to_notify mean_us=50 max_us=50'
echo result-codes-PASS

# Reduced timings from Duo. Held never contributes to drawn statistics.
actual=$(
  {
    echo "${frame}2000000,2000000,2000000,3000000,1053000000,1054000000,1055000000" | sed 's/drawn result=0x5/pending result=0x3/'
    echo "${frame}2102000000,2102000000,2102000000,2103000000,2109000000,2110000000,2111000000" | sed 's/op=swap/op=present/;s/result=0x5/result=0/'
  } | awk -f "${1:-cc_pending.awk}"
)
echo "$actual" | grep -qx 'slow_op=swap state=pending swap_us=1000 start_us=2000 post_us=3000 notified_us=1053000'
echo "$actual" | grep -qx 'slow_op=present state=drawn swap_us=1000 start_us=2102000 post_us=2103000 notified_us=2109000'
[ "$(echo "$actual" | grep -c '^op=swap ' || :)" = 0 ]
echo slow-PASS

echo "$actual" | grep -qx 'slow32_op=present count=1 before_majority=1 notify_majority=0 other=0'
actual=$(awk -f "${1:-cc_pending.awk}" <<EOF
${frame}18000000,18000000,18000000,18000000,33000000,33000000,33000000
${frame}16000000,16000000,16000000,16000000,33000000,33000000,33000000
${frame}17000000,17000000,17000000,17000000,33000000,33000000,33000000
${frame}18000000,18000000,18000000,18000000,32999999,33000000,33000000
EOF
)
echo "$actual" | grep -qx 'slow32_op=swap count=3 before_majority=1 notify_majority=1 other=1'
echo same-frame-PASS
