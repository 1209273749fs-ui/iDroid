#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Run with sh sim/protection.sh bin/idroid-boostd.sh. All files are private fixtures.
set -u
w=$(mktemp -d) || exit 1
CGROUP=$w
PROC=$w
mkdir "$w/pressure" || exit 1
base="$w/apps/uid_12345"
OWN="$base/ios"
mkdir -p "$OWN" || exit 1
LOW_FILE="$w/journal"
NO_PRIORITY="$w/off"
NO_OWN="$w/no-group"
trap 'rm -f "$w/uptime" "$w/pressure/memory" "$w/unit" "$LOW_FILE" "$LOW_FILE.new" "$LOW_FILE.blocked" "$NO_PRIORITY" "$OWN/memory.stat" "$OWN/memory.current" "$OWN/memory.low" "$base/memory.low" "$w/apps/memory.low"; rmdir "$w/pressure" "$OWN" "$base" "$w/apps" "$w"' EXIT
sed -n '/^release_low() {/,/^}/p; /^nap() {/,/^}/p; /^low_burst_due() {/,/^}/p; /^protect_memory() {/,/^}/p' "$1" > "$w/unit" || exit 1
. "$w/unit"
LOW_LAST=0 LOW_BLOCKED=0
fg=1 free=4000000
is_idroid_foreground() { [ "$fg" = 1 ]; }
mem_avail_kb() { echo "$free"; }
log() { :; }
set_all() {
  for f in "$OWN/memory.low" "$base/memory.low" "$w/apps/memory.low"; do echo "$1" > "$f"; done
}
check() {
  for f in "$OWN/memory.low" "$base/memory.low" "$w/apps/memory.low"; do
    [ "$(cat "$f")" = "$1" ] || { echo "BAD expected $1 at $f"; exit 1; }
  done
}
set_all 0
# Replay the sampled pre-gesture values from 053312 (not a timing model).
echo 6337204224 > "$OWN/memory.current"
echo "inactive_file 608677888" > "$OWN/memory.stat"
free=3470124; protect_memory; check 5301600256
: > "$OWN/memory.stat"
echo 6442450944 > "$OWN/memory.current"
free=3145728; protect_memory; check 5368709120
free=4194304; protect_memory; check 5368709120
free=4718592; protect_memory; check 5905580032
free=5242880; protect_memory; check 6442450944
echo "inactive_file 3221225472" > "$OWN/memory.stat"
free=3145728; protect_memory; check 4831838208
echo "inactive_file 1073741824" > "$OWN/memory.stat"
protect_memory; check 5368709120
fg=0; protect_memory; check 0
fg=1; free=4000000; : > "$OWN/memory.stat"
echo 1312096256 > "$OWN/memory.current"
protect_memory; check 1275068416
echo 8589934592 > "$OWN/memory.current"
protect_memory; check 6442450944
echo 4294967296 > "$OWN/memory.current"
echo "inactive_file 1073741824" > "$OWN/memory.stat"
free=4194304; protect_memory; check 4294967296
free=3145728; protect_memory; check 3758096384
free=2097152; protect_memory; check 3221225472
for cold in 4294967295 4294967296 9999999999; do
  echo "inactive_file $cold" > "$OWN/memory.stat"
  protect_memory; check 0
done
echo "inactive_file invalid" > "$OWN/memory.stat"
protect_memory; check 4294967296
echo 8589934592 > "$OWN/memory.current"
free=1500000; protect_memory; check 2147483648
free=999999; protect_memory; check 0
free=5000000; protect_memory; check 6442450944
psi() { echo "full avg10=$1 avg60=1.00" > "$w/pressure/memory"; }
burst() {
  echo "$1 0" > "$w/uptime"
  echo "full avg10=${4:-0.17} avg60=0.00 avg300=0.00 total=$2" > "$w/pressure/memory"
  protect_memory; check "$3"
}
(
  SLOW=0 BOOSTED=1 AWAY_TICKS=0
  sleep() { slept=$((slept+$1)); }
  burst 90 5000000000 6442450944
  echo "91 0" > "$w/uptime"
  for delta in 149999 0 1100000; do
    echo "full avg10=0.00 total=$((delta+1000000))" > "$w/pressure/memory"
    LOW_TOTAL=1000000 slept=0
    nap; check 6442450944
    [ "$LOW_TIME:$slept" = 90:2 ] || exit 21
  done
  LOW_TOTAL=5000000000
  echo "full avg10=0.00 total=5000150000" > "$w/pressure/memory"
  AWAY_TICKS=1; nap; check 6442450944
  AWAY_TICKS=0; nap; check 3221225472
  [ "$LOW_TIME" = 91 ] || exit 22
  burst 92 5000150001 6442450944
) || exit 23
burst 100 5000000000 6442450944
burst 102 5000299999 6442450944
burst 104 5000599999 3221225472
burst 106 5000600000 6442450944
burst 109.18 5001830534 3221225472
burst 111 100 6442450944
burst 119 3000000 6442450944
burst 121 8000000 6442450944
fg=0; protect_memory; check 0; fg=1
burst 123 8500000 6442450944
burst 125 9000000 3221225472 7.01
burst 127 9000001 3221225472 2.00
free=3145727; protect_memory; check 2147483648
free=3145728; protect_memory; check 3221225472
free=5000000
burst 129 9500000 0 10.00
burst 131 9900000 0 3.00
burst 133 9900001 6442450944 1.99
burst 135 10400000 3221225472
psi invalid; protect_memory; check 3221225472
protect_memory; check 3221225472
protect_memory; check 6442450944
free=999999
burst 137 10500000 0
burst 139 11000000 0
free=5000000
fg=0; protect_memory; check 0; fg=1
psi 9.99; protect_memory; check 6442450944
psi 10.00; protect_memory; check 0
psi invalid; protect_memory; check 0
protect_memory; check 0
protect_memory; check 6442450944
psi 68.14; free=1627136; protect_memory; check 0
psi 2.00; free=5000000; protect_memory; check 0
psi 1.99; protect_memory; check 6442450944
psi invalid; protect_memory; check 6442450944
psi 12.00; protect_memory; check 0
fg=0; protect_memory; check 0
psi 3.00; fg=1; protect_memory; check 6442450944
fg=1; protect_memory; touch "$NO_PRIORITY"; protect_memory; check 0
rm -f "$NO_PRIORITY"
# Simulate daemon restart between two writes.
echo '12345 0 67108864' > "$LOW_FILE"
echo 67108864 > "$OWN/memory.low"
release_low; check 0
protect_memory; check 6442450944
echo 4096 > "$base/memory.low"
protect_memory
[ "$(cat "$base/memory.low")" = 4096 ] && [ "$(cat "$w/apps/memory.low")" = 0 ] && [ "$(cat "$OWN/memory.low")" = 0 ] || exit 1
LOW_BLOCKED=0
protect_memory
[ "$(cat "$base/memory.low")" = 4096 ] && [ "$(cat "$w/apps/memory.low")" = 0 ] || exit 1
[ "$(cat "$LOW_FILE.blocked")" = "$$" ] || exit 1
echo 'dynamic protection OK'
