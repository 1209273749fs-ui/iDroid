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
echo PASS
