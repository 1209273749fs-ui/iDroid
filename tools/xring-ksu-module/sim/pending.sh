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
EOF
)
[ "$actual" = "budget_ms=1050 logged=2 previous_alloc_us=123 next_alloc_us=456
budget_ms=50 logged=1 previous_alloc_us=456 next_alloc_us=-1
pending_logs=3 possibly_throttled=1" ]
echo pending-PASS
