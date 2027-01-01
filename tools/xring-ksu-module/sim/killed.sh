#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
S=$(mktemp -d); HERE=$(cd "$(dirname "$0")" && pwd); BOOSTD=$HERE/../bin/idroid-boostd.sh
SECS=2; . "$HERE/setup.sh"; B=$(cat /proc/sys/kernel/random/boot_id)
t() { echo "$2" > st/f; echo $3 > $C; run; is "$1" $4; wait; : ; }
t "killed, ours" "119000000 0 1 1593600000 0 $B" 1593600000 119
t "killed before the write" "119000000 0 1 1593600000 0 $B" 119000000 119
t "another program's since" "119000000 0 1 1593600000 0 $B" 800000000 800
t "another boot's" "119000000 0 1 1593600000 0 other" 1593600000 1593
t "v1.27's" "119000000 0 1 1593600000 0" 1593600000 119
cat log
