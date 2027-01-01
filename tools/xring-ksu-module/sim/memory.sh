#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# sh sim/memory.sh bin/idroid-boostd.sh. Run unprivileged. No daemon startup.
set -u
work=$(mktemp -d) || exit 1
trap 'rm -f "$work"/[0-9]*/oom_score_adj "$work/off"; rmdir "$work"/[0-9]* "$work"' EXIT
sed -n '/^memory_priority() {/,/^}/p' "$1" > "$work/unit" || exit 1
. "$work/unit"
rm -f "$work/unit"
PROC=$work
NO_PRIORITY=$work/off
LOW_SAMPLES=0 PRIORITY_WAIT=0 requests="" free=1200000 fg=1 lookup=1
log() { :; }
mem_avail_kb() { echo "$free"; }
apps_to_keep() { [ "$lookup" = 1 ] || return 1; echo app.vpn; }
settings() { echo app.ime/Service; }
pm() { for x in 1 2 3 4 5 6 7 vpn ime exempt; do echo "package:app.$x"; done; }
ps() {
  printf '%s\n' '1 app.1' '2 app.vpn' '3 app.ime' '4 app.exempt' '5 app.system' '6 app.2' '7 app.2' '8 app.3' '9 app.4' '10 app.5' '11 app.6'
}
is_whitelisted() { [ "$1" = app.exempt ]; }
is_idroid_foreground() { [ "$fg" = 1 ]; }
am() { [ "$1 $2 $3" = 'kill --user current' ] || exit 1; requests="$requests $4"; }
for n in 1 2 3 4 5 6 7 8 9 10 11; do
  mkdir "$work/$n" || exit 1
  echo 910 > "$work/$n/oom_score_adj"
done
echo 899 > "$work/1/oom_score_adj"
memory_priority
[ -z "$requests" ] && [ "$LOW_SAMPLES" = 1 ] || exit 1
free=4194304; memory_priority
[ "$LOW_SAMPLES" = 0 ] || exit 1
free=1000000
touch "$NO_PRIORITY"; memory_priority; memory_priority; rm "$NO_PRIORITY"
[ -z "$requests" ] || exit 1
lookup=0; memory_priority; memory_priority
[ -z "$requests" ] || exit 1
lookup=1; PRIORITY_WAIT=0; fg=0; memory_priority; memory_priority
[ -z "$requests" ] || exit 1
fg=1; PRIORITY_WAIT=0; memory_priority; memory_priority
[ "$requests" = ' app.2 app.3 app.4 app.5' ] || exit 1
requests=""
memory_priority; memory_priority
[ -z "$requests" ] && [ "$PRIORITY_WAIT" = 0 ] || exit 1
mkdir "$work/pressure" || exit 1
free=3900000
echo "some avg10=0.05" > "$work/pressure/memory"
memory_priority; memory_priority
[ -z "$requests" ] && [ "$LOW_SAMPLES" = 0 ] || exit 1
echo "some avg10=1.20" > "$work/pressure/memory"
fg=0
memory_priority; memory_priority
[ "$PRIORITY_WAIT" = 6 ] || exit 1
PRIORITY_WAIT=0; memory_priority; memory_priority
[ "$PRIORITY_WAIT" = 14 ] || exit 1
fg=0; free=1000000; memory_priority; memory_priority
[ "$PRIORITY_WAIT" = 2 ] || exit 1
PRIORITY_WAIT=0; memory_priority; memory_priority
[ "$PRIORITY_WAIT" = 6 ] || exit 1
free=2100000; memory_priority
free=2000000; memory_priority
[ "$PRIORITY_WAIT" = 4 ] || exit 1
free=2621440; memory_priority
free=2000000; memory_priority
[ "$PRIORITY_WAIT" = 0 ] && [ "$LOW_SAMPLES" = 1 ] || exit 1
fg=1; memory_priority
[ "$requests" = ' app.2 app.3 app.4 app.5' ] || exit 1
requests=""; fg=0; free=2306867; PRIORITY_WAIT=0
memory_priority; memory_priority
PRIORITY_WAIT=0; memory_priority; memory_priority
[ "$PRIORITY_WAIT" = 14 ] && [ "$WAS_URGENT" = 1 ] || exit 1
fg=1; free=1572864; memory_priority; memory_priority
[ -n "$requests" ] || { echo "late after 1.5 GiB drop, wait=$PRIORITY_WAIT"; exit 1; }
requests=""; memory_priority; memory_priority
[ -z "$requests" ] || exit 1
free=2306867; PRIORITY_WAIT=14; memory_priority
free=1800000; memory_priority
[ "$PRIORITY_WAIT" = 5 ] || exit 1
rm "$work/pressure/memory"; rmdir "$work/pressure"
echo "memory priority OK"
