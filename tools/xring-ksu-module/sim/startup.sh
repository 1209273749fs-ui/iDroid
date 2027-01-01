#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Actual startup functions with synthetic packages and no Android actions.
set -u
w=$(mktemp -d) || exit 1
trap 'rm -f "$w/unit" "$w/list" "$w/state"; rmdir "$w"' EXIT
sed -n '/^enter_boost() {/,/^}/p; /^stop_android_apps() {/,/^}/p; /^reclaim_ram_once_for_pid() {/,/^}/p' "$1" > "$w/unit"
. "$w/unit"
STATEFILE=$w/state
IDROID_PID=99 SWAPPINESS=0 FORCE_APPS=""
save_originals() { :; }
allow_realtime() { :; }
apply_xring_tuning() { :; }
start_floor() { :; }
start_hold() { :; }
protect_idroid_children() { :; }
no_gestures() { :; }
protect_memory() { [ "$fg" = 1 ] && [ "$STOPPED" = 1 ] || exit 11; low=1; }
leave_boost() { low=0; BOOSTED=0; }
mem_avail_kb() { echo 123; }
kb_to_gb() { echo 1; }
log() { :; }
is_idroid_foreground() { [ "$fg" = 1 ]; }
apps_to_keep() { echo test.keep; }
ps() { printf '%s\n' test.keep test.a test.b; }
am() { exit 12; }
timeout() {
  case "$2 $3" in
    "am help") echo stop-app;;
    "pm list") printf 'package:test.keep\npackage:test.a\npackage:test.b\n';;
    "settings get") echo test.ime/keyboard;;
    "am stop-app")
      [ "$low" = 0 ] && [ "$fg" = 1 ] || exit 13
      echo "$6" >> "$w/list"
      if [ "$switch" = 1 ]; then fg=0; fi;;
    *) exit 14;;
  esac
}
for switch in 0 1; do
  fg=1 low=0 RECLAIMED_PID="" BOOSTED=0
  : > "$w/list"
  enter_boost
  if [ "$switch" = 1 ]; then
    [ "$BOOSTED:$low:$(cat "$w/list")" = 0:0:test.a ] || exit 15
  else
    [ "$BOOSTED:$low:$(cat "$w/list")" = "1:1:test.a
test.b" ] || exit 16
  fi
done
echo startup-PASS
