#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# v1.1: waits for Android to say that the front activity changed; v1.0 asked every second,
# which had system_server dump all its activities while iOS was drawing.
# iDroid iOS focus module daemon
# 2026-12-29 · 小鱼
# iDroid MainActivity/HomeActivity 前台：关闭安卓全面屏手势，隐藏安卓状态栏/导航栏并禁用状态栏展开。
# 其他前台（小米桌面/安卓应用/iDroid SettingsActivity）：恢复安卓基线。
MODDIR=/data/adb/modules/idroid_ios_focus
DIR=/data/adb/idroid-ios-focus
LOG=$DIR/focus.log
PIDFILE=$DIR/daemon.pid
WAITPID=
MODEFILE=$DIR/mode
BASEFILE=$DIR/baseline
LOCKDIR=$DIR/daemon.lock
FLAGS="statusbar-expansion home recents search quick-settings system-icons clock notification-icons"
IOS_POLICY="immersive.full=dev.idroid.panel"
ANDROID_POLICY="immersive.preconfirms=*"
DEFAULT_NAV=2

mkdir -p "$DIR"
log() {
  printf '%s %s\n' "$(date '+%F %T')" "$*" >> "$LOG" 2>/dev/null
  if [ "$(stat -c %s "$LOG" 2>/dev/null || echo 0)" -gt 262144 ]; then
    mv -f "$LOG" "$LOG.1" 2>/dev/null
  fi
}

# Returns when an activity came to the front after $1 (a time of logcat's), or after a minute
# for whatever changed without one. In the background, so that a signal is taken at once.
wait_for_change() {
  began=$(date +%s)
  timeout 60 logcat -b events -v brief -T "$1" -m 1 -s wm_set_resumed_activity wm_on_resume_called wm_on_top_resumed_gained_called >/dev/null 2>&1 &
  WAITPID=$!
  wait "$WAITPID"
  rc=$?
  WAITPID=
  # logcat that fails at once must not have the loop spin
  if [ "$rc" -ne 0 ] && [ $(($(date +%s) - began)) -lt 5 ]; then
    log "logcat ended with $rc; next look in 10 s"
    sleep 10
  fi
}

ensure_baseline() {
  if [ ! -f "$BASEFILE" ]; then
    printf 'NAV_MODE=%s\nPOLICY=%s\n' "$DEFAULT_NAV" "$ANDROID_POLICY" > "$BASEFILE"
  fi
  NAV_MODE=$(sed -n 's/^NAV_MODE=//p' "$BASEFILE" 2>/dev/null | head -1)
  BASE_POLICY=$(sed -n 's/^POLICY=//p' "$BASEFILE" 2>/dev/null | head -1)
  case "$NAV_MODE" in 0|1|2) ;; *) NAV_MODE=$DEFAULT_NAV ;; esac
  [ -n "$BASE_POLICY" ] || BASE_POLICY="$ANDROID_POLICY"
}

top_component() {
  line=$(dumpsys activity activities 2>/dev/null | grep -m1 'topResumedActivity=' | head -1)
  if [ -z "$line" ]; then
    line=$(dumpsys activity activities 2>/dev/null | grep -m1 'ResumedActivity:' | head -1)
  fi
  if [ -n "$line" ]; then
    printf '%s\n' "$line" | grep -oE '[A-Za-z0-9_.]+/[A-Za-z0-9_.$]+' | tail -1
    return 0
  fi
  line=$(dumpsys window windows 2>/dev/null | grep -m1 'mCurrentFocus' | head -1)
  [ -n "$line" ] && printf '%s\n' "$line" | grep -oE '[A-Za-z0-9_.]+/[A-Za-z0-9_.$]+' | tail -1
}

is_ios_top() {
  case "$1" in
    dev.idroid.panel/.MainActivity|dev.idroid.panel/.HomeActivity) return 0 ;;
    *) return 1 ;;
  esac
}

flags_state() {
  dumpsys statusbar 2>/dev/null | awk '
    /mDisabled1=/ { for (i=1;i<=NF;i++) if ($i ~ /^mDisabled1=/) d1=$i }
    /mDisabled2=/ { for (i=1;i<=NF;i++) if ($i ~ /^mDisabled2=/) d2=$i }
    END { print d1, d2 }
  '
}

flags_are_clear() {
  st=$(flags_state)
  case "$st" in
    *mDisabled1=0x0*mDisabled2=0x0*|*mDisabled1=0*mDisabled2=0*) return 0 ;;
    *) return 1 ;;
  esac
}

apply_ios_flags() {
  cmd statusbar send-disable-flag $FLAGS >/dev/null 2>&1
}

apply_ios() {
  settings put secure navigation_mode 0
  settings put global policy_control "$IOS_POLICY"
  apply_ios_flags
  log "IOS mode nav=0 policy=$IOS_POLICY flags=on"
}

apply_android() {
  cmd statusbar send-disable-flag none >/dev/null 2>&1
  settings put global policy_control "$BASE_POLICY"
  settings put secure navigation_mode "$NAV_MODE"
  log "ANDROID mode nav=$NAV_MODE policy=$BASE_POLICY flags=off"
  if [ "$1" = "stabilize" ]; then
    n=0
    while [ "$n" -lt 3 ]; do
      sleep 1
      [ "$(settings get secure navigation_mode)" = "$NAV_MODE" ] && break
      settings put secure navigation_mode "$NAV_MODE"
      log "reassert nav=$NAV_MODE after reset"
      n=$((n + 1))
    done
  fi
}

cleanup() {
  [ -n "$WAITPID" ] && kill "$WAITPID" 2>/dev/null
  log "daemon exiting, restoring Android baseline"
  apply_android
  if [ "$(cat "$PIDFILE" 2>/dev/null)" = "$$" ]; then rm -f "$PIDFILE"; fi
  if [ "$(cat "$LOCKDIR/pid" 2>/dev/null)" = "$$" ]; then rm -rf "$LOCKDIR"; fi
}

cmd_restore() {
  ensure_baseline
  apply_android
  echo "restored: nav=$(settings get secure navigation_mode) policy=$(settings get global policy_control) disabled=$(flags_state)"
}

cmd_status() {
  ensure_baseline
  echo "mode=$(cat "$MODEFILE" 2>/dev/null)"
  echo "pid=$(cat "$PIDFILE" 2>/dev/null)"
  echo "top=$(top_component)"
  echo "nav=$(settings get secure navigation_mode) force_fsg=$(settings get global force_fsg_nav_bar)"
  echo "policy=$(settings get global policy_control)"
  echo "disabled=$(flags_state)"
  echo "baseline_nav=$NAV_MODE baseline_policy=$BASE_POLICY"
}

cmd_daemon() {
  ensure_baseline
  if [ -d "$LOCKDIR" ]; then
    old=$(cat "$LOCKDIR/pid" 2>/dev/null)
    if [ -n "$old" ] && kill -0 "$old" 2>/dev/null; then
      echo "already running pid=$old"
      return 0
    fi
    rm -rf "$LOCKDIR"
  fi
  mkdir -p "$LOCKDIR" || exit 1
  echo $$ > "$LOCKDIR/pid"
  echo $$ > "$PIDFILE"
  trap 'cleanup; trap - EXIT; exit 0' TERM INT HUP
  trap 'cleanup' EXIT
  log "daemon started pid=$$ baseline_nav=$NAV_MODE baseline_policy=$BASE_POLICY"
  while [ "$(getprop sys.boot_completed 2>/dev/null)" != "1" ]; do sleep 2; done
  mode=""
  while :; do
    since=$(date "+%m-%d %H:%M:%S.%N" | cut -c1-18)
    comp=$(top_component)
    target=""
    if is_ios_top "$comp"; then
      target=ios
    elif [ -n "$comp" ]; then
      target=android
    fi
    if [ -n "$target" ] && [ "$target" != "$mode" ]; then
      if [ "$target" = "ios" ]; then apply_ios; else apply_android stabilize; fi
      mode="$target"
      echo "$mode" > "$MODEFILE"
    fi
    if [ "$mode" = "ios" ]; then
      if ! flags_are_clear; then :; else apply_ios_flags; fi
      if [ "$(settings get secure navigation_mode)" != "0" ] || [ "$(settings get global policy_control)" != "$IOS_POLICY" ]; then
        apply_ios
        log "revalidate iOS settings"
      fi
    elif [ "$mode" = "android" ]; then
      if ! flags_are_clear; then cmd statusbar send-disable-flag none >/dev/null 2>&1; fi
    fi
    wait_for_change "$since"
    sleep 0.3  # what came to the front has settled
  done
}

case "$1" in
  daemon) cmd_daemon ;;
  once)
    ensure_baseline
    comp=$(top_component)
    if is_ios_top "$comp"; then apply_ios; else apply_android; fi
    ;;
  restore) cmd_restore ;;
  status) cmd_status ;;
  *) echo "usage: $0 daemon|once|restore|status"; exit 1 ;;
esac
