#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
fixture() {
  # One global completion before the panel starts. Offset 0 violates
  # the first lower bound even when the clock interval is still unbounded.
  echo "frames: 1 swaps"
  i=0
  while [ "$i" -lt 12 ]; do
    echo "touch path: ms=$((100+i*10)) panel=1 active=1 phase=$((i%2*2)) edge=1 hid=1 entered=$i queued=$i taken=$i done=$i"
    echo "frames: 1 swaps in 10 ms; behind others 0 ms, for the picture 2 ms each (longest 2); 10+2"
    i=$((i+1))
  done
}
out=$(fixture | awk -f "$1")
case "$out" in "offset=1 frames=11 late=0 mean_ms=2.00 max_ms=2 "*) ;; *) exit 1;; esac
if fixture | sed 's/ms=130 /ms=999 /' | awk -f "$1"; then exit 1; fi
if fixture | sed 's/panel=1/panel=0/' | awk -f "$1"; then exit 1; fi
if fixture | sed 's/10+2$/invalid/' | awk -f "$1"; then exit 1; fi
echo window-PASS
