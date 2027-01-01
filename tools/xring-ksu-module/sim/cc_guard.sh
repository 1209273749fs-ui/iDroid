#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
. "$1"
cc_check 439 65535 10 1
cc_check 439 65536 10 1
cc_check 439 65535 10 1
cc_check 439 65535 9 1
cc_check 439 65535 10 1
if cc_check 290 16384 18 1; then exit 1; fi
if cc_check 290 300000 0 0; then exit 1; fi
[ "$cc_reason" = pressure ]
cc_reason=
if cc_check 440 100000 0 1; then exit 1; fi
[ "$cc_reason" = temperature ]
cc_reason=
if cc_check 300 "" 1 1; then exit 1; fi
[ "$cc_reason" = missing ]
cc_reason=
if cc_check 300 100000 1 0; then exit 1; fi
[ "$cc_reason" = foreground ]
trace=$(mktemp)
trap 'rm -f "$trace"' EXIT
frame="plane stages: swap 12 layers 1 sync+resize 500 us render+submit 800 us"
echo "$frame busy 0 ok 1" > "$trace"
cc_offset=$(wc -c < "$trace")
cc_last=100
echo "$frame busy 1 ok 1" >> "$trace"
echo "$frame busy 0 ok 0" >> "$trace"
cc_progress "$trace" 102.99
[ "$cc_last" = 100 ]
if cc_progress "$trace" 103; then exit 1; fi
echo "$frame busy 0 ok 1" >> "$trace"
cc_progress "$trace" 104
[ "$cc_last" = 104 ]
cc_progress "$trace" 106
if cc_progress "$trace" 107; then exit 1; fi
: > "$trace"
if cc_progress "$trace" 108; then exit 1; fi
echo PASS
