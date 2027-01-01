#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The module's GPU clock, simulated on a computer: about 75 s, all at once. Any BAD line is a failure.
HERE=$(cd "$(dirname "$0")" && pwd); O=$(mktemp -d)
for x in taps_and_touches long_game control_center killed; do bash "$HERE/$x.sh" > "$O/$x" 2>&1 & done; wait
for x in taps_and_touches long_game control_center killed; do echo "== $x"; cat "$O/$x"; done
! grep -q BAD "$O"/*
