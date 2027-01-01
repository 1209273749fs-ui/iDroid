#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
S=$(mktemp -d); HERE=$(cd "$(dirname "$0")" && pwd); BOOSTD=$HERE/../bin/idroid-boostd.sh
# game: a slide over an edge each second, 0.2 s long, for 50 s; then 11 s of rest
SECS=70; . "$HERE/setup.sh"; run
hi=0; n=0; first=; for k in $(seq 50); do w 'e\n'; sleep .2; w 'h\ns\ne\n'; for q in 1 2 3; do sleep .24; n=$((n+1)); [ $(v) = 1593 ] && hi=$((hi+1)) || first=${first:-$k}; done; done
echo "game: whole in $hi of $n looks, let go first in second $first"; sleep 13; w 'e\n'; sleep .3; is "after a rest" 1593; grep -a . log | tail -2; wait
