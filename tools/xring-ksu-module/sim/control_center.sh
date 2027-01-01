#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
S=$(mktemp -d); HERE=$(cd "$(dirname "$0")" && pwd); BOOSTD=$HERE/../bin/idroid-boostd.sh
SECS=40; . "$HERE/setup.sh"; run
# pulls of Control Center as cc_stage.sh does them, 7 in a row
bad=0; for k in 1 2 3 4 5 6 7; do w 't\n'; sleep .05; w 'e\n'; sleep .4; [ $(v) = 1593 ] || bad=$((bad+1)); w 't\ns\ne\n'; sleep .85; [ $(v) = 1593 ] || bad=$((bad+1)); sleep .45; w 'e\n'; sleep .15; w 'h\ns\ne\n'; sleep .7; [ $(v) = 1593 ] || bad=$((bad+1)); sleep .5; done; echo "pulls: $bad of 21 looks without"
sleep 3; is rest 119
w 's\n'; sleep .3; : > noread; sleep 2; echo "unreadable: $(cat st/f)"; is "stands while unreadable" 1593; rm noread; sleep 1.6; is "given back then" 119; cat st/f
mv st st2; sleep 2.2; w 's\n'; sleep .4; is "no paper, no raise" 119; mv st2 st; wait; cat log
