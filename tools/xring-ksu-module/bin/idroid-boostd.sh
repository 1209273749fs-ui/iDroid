#!/system/bin/sh
# iDroid XRING O3 Boost Daemon v1.39 for Xiaomi 18 Fold (lhasa / HyperOS 4.0)
# v1.39: looks after whichever of iDroid and Tianmen, each with an iOS of its own, is in front.
# v1.37: leave part of large groups reclaimable before a PSI spike.
# v1.36: extra short-burst headroom only with at least 3 GiB available.
# v1.35: finish bounded startup cleanup before enabling memory.low.
# v1.34: limit short bursts to a 2 GiB soft budget before full release.
# v1.33: react to a short full PSI burst before avg10 catches up.
# v1.32: publish short-lived pressure hint as app UID.
# v1.31: restart stall sampling on each foreground entry.
# v1.30: adjust soft protection for cold file pages and sustained stalls.
# v1.29: under sustained memory pressure while iOS is in front, ask Android
# to reclaim a bounded set of cached user apps. idroid-no-memory-priority opts out.
# v1.28 changes:
# - A slide in over an edge (Control Center, the way home: "e", v2.2.6) has the whole clock for 1 s
#   from where it begins and from where it lifts, however many taps came before: pulls a second or two
#   apart were taken for a game's taps, and had none from the third on. One purse of 25 s, filled half
#   as fast as it is spent, ends the whole clock for every kind of word.
# - A floor is raised only once what to put back is on paper, and one that cannot be read is still ours.
# v1.27 changes:
# - The whole clock again while iDroid says that the display's pictures come late because of the GPU
#   ("b", v2.2.4), within a touch's own time alone. Since v1.24 a touch has half the clock after
#   0.4 s: as Control Center is pulled down a picture then took the GPU 8 to 12 ms of the 8.3 there
#   are, and stood up to 70 ms (v2.2.3); with the whole one throughout 6.5 ms (v2.0.4).
#   Not with a file /data/adb/idroid-no-catch-up.
# v1.26 changes:
# - HyperOS's own gestures of three fingers are off while iOS is in front: a hand that wiped the screen
#   split it in two (v2.1.3, DEVELOPMENT_LOG 5.164). Sideways (split screen), up (its assistant) and a
#   long press (part of a screenshot); down, the screenshot, stays. What stood there is kept on paper
#   and put back as iOS is left. Not with a file /data/adb/idroid-keep-gestures.
# - Who plays and rests for 10 s, as at a song's end, gets half the GPU's clock for the next taps, not
#   the whole.
# v1.25 changes:
# - A game's pauses of 2 s gave it the whole clock again for the next 5 s, 11 of 29 s in all (v2.1.2,
#   DEVELOPMENT_LOG 5.161). Who taps for 5 s without a rest twice within a minute is playing: from then
#   on only a rest of 10 s counts, and touches raise nothing. A swipe home ends that at once ("h" of
#   iDroid v2.1.3), so apps opened and closed in quick turns keep their floor. Scrolling is as it was.
# v1.24 changes:
# - The GPU's floor costs less while a finger is down: its whole clock for the first 0.4 s of a touch,
#   then about half until 1.5 s after the last word. It stood at the whole clock for over half of a
#   scroll and took 0.8 W (v2.1.1, 6.2 W against 5.4 W).
# - It lets go of who never rests: 5 s of taps or touches with no gap of 2 s are a game, which had the
#   whole clock from its first note to its last. A gap of 2 s starts anew. An app's opening after a
#   long scroll still has it whole. The switch-off file now works in the middle of a hold too.
# - A word cut in two as the wait for it ended was taken for two, the second for an app's opening. The
#   halves are now joined, and what is no word does nothing.
# - A floor that the system wrote is never lowered and is what is put back; a clock that was not raised
#   is left alone; one that could not be put back is tried again, and the log says so.
# v1.23 changes:
# - iOS goes on where Android ends the app alone, and the next visit finds it as it was (own_group).
# - iOS out of sight for 30 s gets slow CPUs and clocks, and is fast again at once (slow_ios).
# - A lent thread that could not be read for a moment is not taken for one that was given back.
# v1.22 changes:
# - CPUs are lent until a moment that the word names (iDroid v2.0.11): they are taken back then by this
#   daemon itself, a word read later is not followed, lending and ending are two words, and a thread
#   that has other CPUs by now is left alone. One that goes back is no longer taken for a new loan.
# v1.21 changes:
# - A thread's CPUs are put back as this daemon ends, and a word that comes late reaches no other
#   thread that has the number since (iDroid v2.0.10 says when it began).
# - The GPU's floor ends 1.5 s after the last word by the clock: a word about CPUs held it longer.
# v1.20 changes:
# - Gives a thread of iDroid the CPUs it asks for (iDroid v2.0.9, "c TID MASK" on the pipe): HyperOS
#   keeps the main thread of an app on CPUs 4-9 whatever the app itself asks, and lets root change it
#   (V2.0.8_DIAG). Only threads of iDroid's user, from a touch to 2.5 s after it; no clock is touched.
#   Not with a file /data/adb/idroid-no-cores.
# v1.19 changes:
# - Ends what a daemon that was killed left holding iOS's shared libraries: it would have gone on beside
#   the new one, and past a turning off.
# v1.18 changes:
# - Keeps the pages of iOS's shared libraries that many processes use in memory (384 MiB at most) while
#   iOS is in front, with iDroid's own program (ikernel --hold-cache, iDroid v2.0.5). Over half of
#   kswapd0's time as iOS started went into asking who uses them (v2.0.4, 20 s after a start). It lets go
#   by itself where memory runs short and ends with iDroid. /data/adb/idroid-hold-mib holds another
#   number of MiB, 0 for none.
# v1.17 changes:
# - Forgets what the LRU was only once it reads back as undone.
# - The minute's record tells the oom_score_adj of iDroid's main process: it alone is not kept from
#   the killers here, and was what the kernel's chose both times.
# v1.16 changes:
# - The new LRU is off, and what v1.15 turned on is undone: with it the kernel's OOM killer ended
#   iDroid twice within minutes, which had not been seen before. Only with a file
#   /data/adb/idroid-new-lru, for a later test. swappiness is Android's own (60).
# v1.15 changes:
# - Changes the LRU only while iDroid is closed and memory is free. The kernel flips its switch
#   before it has moved the pages (lru_gen_change_state), and who has to free memory in between may
#   find none; v1.14 did it as iOS started, when everything asks for memory.
# - Its own turning off no longer counts as someone else's. Without the new LRU swappiness is
#   Android's own.
# v1.14 changes:
# - How Android finds memory to free. As iOS starts, 19% of all CPU time went there and 4% to reading
#   back what it had dropped (v2.0.2, 20 s after a start). Most of it asked, a page at a time, which
#   of 150 processes had used a page of iOS's shared libraries: swappiness 10, ours since v1.0, sent
#   it to those pages first. Now 100, for zram costs less than that; HyperOS has 60.
# - Turns on the kernel's multi-generational LRU, which reads page tables a process at a time and
#   is Android's default; HyperOS has the older lists. It stays on until this module stops: turning
#   it moves every page to other lists. With a file /data/adb/idroid-old-reclaim both are as before.
# v1.13 changes:
# - The GPU's floor also from each touch to 1.5 s after the last, only with a file
#   /data/adb/idroid-gpu-touch: after some seconds of rest the clock stood at 119 to 238 MHz and the
#   first frames of a slide took three times as long; all of a scroll more than twice (v2.0.2).
#   iDroid v2.0.3 tells of touches while switch.touch stands beside its pipe.
# v1.12 changes:
# - Leaves the GPU's other clock alone: held at its ceiling, half the frames of an opening took 12 to
#   14 ms to the glass, and 5 ms where the core's alone was held (v2.0.1, three runs in turn).
# v1.11 changes:
# - HyperOS puts its own floors back within a moment of ours, so ours are held: looked at every 0.1 s
#   for as long as an app opens or closes.
# - The GPU's other clock goes up as far as the core's. With the core at 1.4 GHz it stood at 316 MHz
#   and a frame took no less time than at 1 GHz. /data/adb/idroid-gpu-top holds another floor for it
#   in MHz, 0 for none.
# v1.10 changes:
# - The GPU's floor did not work in the test of v2.0.1: its reader was not there in any recording,
#   and no one was told. The pipe is now also looked for through iDroid's own process, the log says
#   when the reader stands ready or why not, and each raise is counted in a file.
# - The floor is the clock's whole ceiling: the GPU was busy all through every opening, and at
#   1392 MHz a frame still took it 10 ms of the 8.3 there are.
# v1.9 changes:
# - As an iOS app opens or closes, and for 1.5 s, the GPU's clock has a floor: left alone it took
#   0.6 s to follow the work, most of the animation (v2.0 recordings). The user asked for it, for
#   this alone. The ceiling, which heat lowers, stays Android's. iDroid v2.0.1 says when
#   (switch.fifo). Not with a file /data/adb/idroid-no-gpu-floor.
# - No compaction of memory ahead of need while iOS is in front (compaction_proactiveness 0).
# v1.8 changes:
# - Lets iDroid's processes ask for the lowest real-time priority (RLIMIT_RTPRIO 1), which its GPU
#   host does for the threads that hand a frame on (v108). Changes no thread itself. Not with a file
#   /data/adb/idroid-no-rt.
# - Looks after kswapd0's CPUs every 2 s: it was back on all ten at the end of a test.
# v1.7 changes:
# - The kernel's memory reclaim (kswapd0, kcompactd0, zram_copy_worker) stays off the two prime
#   CPUs, which iDroid v102 keeps for the threads that draw: it took them for 2.8 s of 20 s.
# - Notes when iDroid's GPU host ends, with what Android says it killed around then.
# v1.6 changes:
# - watermark_scale_factor 60 while iOS is in front: Android frees memory a little earlier, so that
#   an allocation of iOS seldom has to do it itself (one held a drawing thread for 0.2 s).
# v1.5 changes:
# - Costs next to nothing itself: it started an awk for every process on the phone each ~16s and
#   now reads them all with one grep, and records temperatures once a minute.
# v1.4 changes:
# - Android's WeChat, which starts itself again within 3 s of a stop, is force-stopped, and
#   may start by itself again once iOS is left.
# v1.3 changes:
# - Stops the Android apps the user installed while iOS is in use (stop_android_apps): at once
#   as iDroid starts, and after a minute in iOS when it is come back to.
# v1.2 changes:
# - Thermal profiler resolves /proc/<pid>/comm for libikernel.so so exact iOS guest process
#   names (e.g. iOS:SpringBoard, iOS:photoanalysisd) appear in TOP CPU%.
# v1.1 changes:
# - Fixes Control Center / notification stutter: NEVER runs drop_caches while iDroid is
#   running (which evicted iOS's 2 GB dyld_shared_cache), runs am kill-all only ONCE per
#   new iDroid launch, and adds a 6s debounce on leaving foreground.
# - Removes top-app uclamp.min=15 to avoid forcing unnecessary voltage/heat.
# - Adds lightweight in-foreground thermal + battery Watt + top-CPU process profiler
#   (/data/local/tmp/idroid-thermal.log) sampled once a minute while iDroid is on screen.

PKG="${PKG:-dev.idroid.panel}"  # the app whose iOS this looks after; follow_front changes it
PIDFILE="/data/local/tmp/idroid-boostd.pid"
LOGFILE="/data/local/tmp/idroid-boost.log"
THERMALLOG="/data/local/tmp/idroid-thermal.log"
STATEFILE="/data/local/tmp/idroid-boost.state"
WHITELIST="/data/adb/idroid-boost-whitelist.txt"
KEEPLIST="/data/adb/idroid-keep.txt"  # packages never stopped, one a line, exact names
FORCE_APPS="com.tencent.mm"  # those that start themselves again after a plain stop
FORCED="/data/local/tmp/idroid-boost.forced"  # those force-stopped now, one a line
STOP_AFTER_TICKS=30       # 30 ticks * 2s: a short look at iOS stops nothing
LEAVE_DEBOUNCE=3          # 3 ticks * 2s = 6s grace period for Control Center / notifications

# Single-instance guard
trap '' HUP
if [ -f "$PIDFILE" ]; then
  OLD_PID=$(cat "$PIDFILE" 2>/dev/null)
  if [ -n "$OLD_PID" ] && [ "$OLD_PID" != "$$" ] && [ -d "/proc/$OLD_PID" ]; then
    exit 0
  fi
fi
echo "$$" > "$PIDFILE"

log() {
  ts=$(date '+%H:%M:%S' 2>/dev/null || echo "00:00:00")
  echo "[$ts] $1" >> "$LOGFILE"
  if [ -f "$LOGFILE" ]; then
    lines=$(wc -l < "$LOGFILE" 2>/dev/null)
    if [ "${lines:-0}" -gt 200 ]; then
      tail -n 140 "$LOGFILE" > "${LOGFILE}.tmp" && mv -f "${LOGFILE}.tmp" "$LOGFILE"
    fi
  fi
}

read_val() {
  [ -r "$1" ] && cat "$1" 2>/dev/null
}

write_val() {
  [ -w "$2" ] && printf '%s' "$1" > "$2" 2>/dev/null
}

mem_avail_kb() {
  awk '/^MemAvailable:/ {print $2; exit}' /proc/meminfo 2>/dev/null
}

kb_to_gb() {
  awk -v k="${1:-0}" 'BEGIN {printf "%.2f", k/1048576}'
}

# The GPU's floor as an app opens or closes. The core clock alone: the other one
# raised too makes the frames later.
SWITCH_FIFO="${SWITCH_FIFO:-/data/data/$PKG/files/duo/switch.fifo}"
DEVFREQ="${DEVFREQ:-/sys/class/devfreq}"
NO_FLOOR="${NO_FLOOR:-/data/adb/idroid-no-gpu-floor}"
TOUCH_TOO="${TOUCH_TOO:-/data/adb/idroid-gpu-touch}"
NO_CORES="${NO_CORES:-/data/adb/idroid-no-cores}"
NO_CATCH_UP="${NO_CATCH_UP:-/data/adb/idroid-no-catch-up}"
PROC="${PROC:-/proc}"
FLOOR_CORE=1593600000
FLOOR_TOP=0  # none
TOP_FILE="${TOP_FILE:-/data/adb/idroid-gpu-top}"
FLOOR_FOR=150    # hundredths of a second, after an app's opening or closing and after a touch
FLOOR_FIRST=40   # of a touch: with the whole clock. Then with half of it.
FLOOR_BEHIND=30  # from each word that the display is behind: with the whole clock, in a touch's time
FLOOR_MOST=500   # without a rest: who goes on for longer is left to Android
FLOOR_REST=200   # what a rest is
FLOOR_EDGE=100   # after a slide in over an edge begins, and after it lifts
# The whole clock has a purse, whoever asks for it and whatever "h" says: it holds 25 s, pays two for
# each one that the clock stands whole and gets one for each that it does not (so these are halves of
# hundredths). Empty, there is none before 10 s without.
FLOOR_PURSE=5000
FLOOR_AGAIN=1000
FLOOR_LONG=1000  # and for who plays: has had the 5 s of taps twice within
FLOOR_PLAY=6000  # this long
FLOOR_HALF=700000000  # the lowest clock from here up
FLOOR_PID=""
FIFO=""         # where the pipe was found
FIFO_MISSED=0   # looks in a row that found none
# For a test to compare before and after: raises, failures, and the last one's clock before and after.
FLOOR_COUNT="${FLOOR_COUNT:-/data/local/tmp/idroid-floor.count}"

# What is put back: the system's last floors. The third is 1 while this module's stand, and then come
# those, for the next daemon to undo where this one was killed.
FLOOR_STATE="${FLOOR_STATE:-/data/adb/idroid-floor.state}"

# $1: a clock. Prints its floor, 0 where it cannot be read.
floor_of() {
  v=""
  read -r v 2>/dev/null < "$DEVFREQ/$1/min_freq"
  floor=${v:-0}
  [ -n "$v" ]
}

# On paper whole or not at all: $seen_core $seen_top, $1: whether raised, $2 $3: what was written.
BOOT=$(cat "$PROC/sys/kernel/random/boot_id" 2>/dev/null)
on_paper() {
  echo "$seen_core $seen_top $1 $2 $3 ${BOOT:--}" 2>/dev/null > "$FLOOR_STATE.new" || return 1
  line=""; read -r line 2>/dev/null < "$FLOOR_STATE.new"
  [ "$line" = "$seen_core $seen_top $1 $2 $3 ${BOOT:--}" ] && mv -f "$FLOOR_STATE.new" "$FLOOR_STATE" 2>/dev/null
}

# $1: a floor read. Fails for one that was never read.  This shell counts in 32 bits.
is_floor() {
  case "$1" in ''|*[!0-9]*) return 1 ;; esac
  [ "$1" -gt 0 ] && [ "$1" -lt 2147483647 ]
}

set_floor() { is_floor "$2" && echo "$2" 2>/dev/null > "$DEVFREQ/$1/min_freq"; }

# $1: a clock, $2: the floor wanted. A floor that is not the one written here last (put_) is the
# system's (seen_): it is never lowered, and it is what is put back. Written values are read back.
# Fails where the floor is under the one wanted and stays there.
hold_floor() {
  eval "put=\$put_$1 seen=\$seen_$1 aimed=\$aimed_$1"
  floor_of "gpufreq_$1"
  is_floor "$floor" || return 1
  if [ "$floor" != "$put" ]; then
    [ "$put" = 0 ] || held=$((held + 1))
    seen=$floor; put=0
  fi
  aim=$2; [ "$seen" -gt "$aim" ] && aim=$seen
  most=0; read -r most 2>/dev/null < "$DEVFREQ/gpufreq_$1/max_freq"
  is_floor "$most" && [ "$most" -lt "$aim" ] && aim=$most  # heat's ceiling goes before
  eval "seen_$1=\$seen put_$1=\$put"
  [ "$put" = 0 ] && [ "$floor" -ge "$aim" ] && return 0      # the system's own is enough
  [ "$put" != 0 ] && [ "$aimed" = "$aim" ] && return 0       # ours stands, rounded or not
  # On paper before it is done, for the next daemon where this one is killed in between.
  # Not on paper, not done.
  if [ "$1" = core ]; then on_paper 1 "$aim" "$put_top"; else on_paper 1 "$put_core" "$aim"; fi || return 1
  raised=1
  set_floor "gpufreq_$1" "$aim"
  was=$floor
  floor_of "gpufreq_$1" || floor=$aim  # it may well stand
  if [ "$floor" = "$was" ]; then return 1; fi
  eval "put_$1=\$floor aimed_$1=\$aim"
  [ "$floor" = "$aim" ] || on_paper 1 "$put_core" "$put_top"  # rounded
  return 0
}

# $1: a clock. Puts back what was there, unless the system has written another since.
give_back() {
  eval "put=\$put_$1 seen=\$seen_$1"
  [ "$put" = 0 ] && return 0
  floor_of "gpufreq_$1" || return 1  # not read: it may be ours still
  if [ "$floor" = "$put" ]; then
    set_floor "gpufreq_$1" "$seen"
    floor_of "gpufreq_$1" || return 1
    [ "$floor" = "$put" ] && [ "$seen" != "$put" ] && return 1
    gave=1
  fi
  eval "put_$1=0"
}

# The clock for a touch that goes on, in half.
half_clock() {
  half=$FLOOR_CORE
  read -r clocks 2>/dev/null < "$DEVFREQ/gpufreq_core/available_frequencies" || { half=$FLOOR_HALF; return; }
  for c in $clocks; do
    is_floor "$c" && [ "$c" -ge "$FLOOR_HALF" ] && [ "$c" -lt "$half" ] && half=$c
  done
  [ "$half" = "$FLOOR_CORE" ] && half=$FLOOR_HALF
}

# A word: "b" of a display whose pictures come late, "t" of a finger that is down, moves or lifts, "s" of a tap or an app that opens or closes, "e"
# of a slide in over an edge, as it begins and as it lifts (Control Center, the way home), "h"
# before the "s" of a swipe home, which ends a game. Until when the floor stands whole for each kind
# (edge_end, tap_end, first_end of a touch, behind_end) and at half (half_end). None ends another's.
heed() {
  read_clock
  count_whole
  if [ "$1" = e ]; then
    # Not one of the taps: pulls of Control Center a second or two apart had none after the first 5 s,
    # nor for the 10 s after, and the GPU then drew glass over the whole screen at 240 to 850 MHz. The
    # purse alone ends these.
    edge_end=$((now + FLOOR_EDGE))
  elif [ "$1" = h ]; then
    tap_last=0; tap_rest=$FLOOR_REST; tap_out=0; tap_soft=0; tap_spent=-$FLOOR_PLAY
  elif [ "$1" = b ]; then
    # Only while a touch has its half clock, which ends 5 s after its first: this lengthens nothing. A
    # game's taps have theirs on purpose.
    [ "$now" -lt "$half_end" ] && [ "$tap_soft" = 0 ] && [ ! -e "$NO_CATCH_UP" ] || return
    [ "$whole" = 1 ] || caught_up=$((caught_up + 1))
    behind_end=$((now + FLOOR_BEHIND))
    [ "$behind_end" -gt "$half_end" ] && behind_end=$half_end
  elif [ "$1" = t ]; then
    [ "$tap_rest" = "$FLOOR_LONG" ] && [ $((now - tap_spent)) -lt "$FLOOR_PLAY" ] && return
    [ $((now - touch_last)) -ge "$FLOOR_REST" ] && touch_run=$now
    fresh=$((now - touch_last)); touch_last=$now
    [ $((now - touch_run)) -ge "$FLOOR_MOST" ] && { half_end=0; return; }
    [ "$fresh" -ge 60 ] && first_end=$((now + FLOOR_FIRST))
    half_end=$((now + FLOOR_FOR))
    [ "$half_end" -gt $((touch_run + FLOOR_MOST)) ] && half_end=$((touch_run + FLOOR_MOST))
  elif [ "$1" = s ]; then
    if [ $((now - tap_last)) -ge "$tap_rest" ]; then
      tap_run=$now; tap_out=0; tap_soft=0
      if [ $((now - tap_spent)) -ge "$FLOOR_PLAY" ]; then tap_rest=$FLOOR_REST; elif [ "$tap_rest" = "$FLOOR_LONG" ]; then tap_soft=1; fi
    fi
    tap_last=$now
    if [ $((now - tap_run)) -ge "$FLOOR_MOST" ]; then
      [ "$tap_out" = 0 ] && [ $((now - tap_spent)) -lt "$FLOOR_PLAY" ] && tap_rest=$FLOOR_LONG
      tap_out=1; tap_spent=$now; let_go=$((let_go + 1)); tap_end=0; first_end=0
      [ "$tap_soft" = 1 ] && half_end=0
      return
    fi
    if [ "$tap_soft" = 1 ]; then
      half_end=$((now + FLOOR_FOR))
      [ "$half_end" -gt $((tap_run + FLOOR_MOST)) ] && half_end=$((tap_run + FLOOR_MOST))
      return
    fi
    tap_end=$((now + FLOOR_FOR))
    [ "$tap_end" -gt $((tap_run + FLOOR_MOST)) ] && tap_end=$((tap_run + FLOOR_MOST))
  fi
}

# Brings the purse up to `now`. whole: whether the floor has stood whole since the last time.
count_whole() {
  if [ "$whole" = 1 ]; then purse=$((purse - 2 * (now - counted_at))); else purse=$((purse + now - counted_at)); fi
  counted_at=$now
  [ "$purse" -gt "$FLOOR_PURSE" ] && purse=$FLOOR_PURSE
  if [ "$purse" -le 0 ]; then
    [ "$broke" = 1 ] || emptied=$((emptied + 1))
    purse=0; broke=1
  elif [ "$purse" -ge "$FLOOR_AGAIN" ]; then
    broke=0
  fi
}

# The floor wanted now, in `wants`. Fails for none.
wanted() {
  count_whole
  whole=0
  if [ "$broke" = 0 ] && { [ "$now" -lt "$edge_end" ] || [ "$now" -lt "$tap_end" ] || [ "$now" -lt "$first_end" ] || [ "$now" -lt "$behind_end" ]; }; then
    whole=1; wants=$FLOOR_CORE
  elif [ "$now" -lt "$half_end" ]; then
    wants=$half
  else
    return 1
  fi
}

note_floors() {
  floor_of gpufreq_top; [ "$floor" -gt 0 ] && [ "$floor" -lt "$top" ] && top=$floor
  floor_of gpufreq_core; [ "$floor" -gt 0 ] && [ "$floor" -lt "$core" ] && core=$floor
}

# The other clock's floor, in want_top.
top_wanted() {
  mhz=""
  read -r mhz 2>/dev/null < "$TOP_FILE"
  case "$mhz" in
    ''|*[!0-9]*) want_top=$FLOOR_TOP ;;
    *) [ "$mhz" -gt 1593 ] && mhz=1593; want_top=$((mhz * 1000000)) ;;
  esac
}

# Fails where a floor could not be put back: it is on paper as raised still, and tried again.
lower_floor() {
  [ "$raised" = 1 ] || return 0
  undone=0; gave=0
  give_back core || undone=1
  give_back top || undone=1
  if [ "$undone" = 1 ]; then
    on_paper 1 "$put_core" "$put_top"
    [ "$told_undone" = 1 ] || log "【显卡最低频率没有还原成】仍是 $((put_core / 1000000))，会接着试"
    told_undone=1
    return 1
  fi
  raised=0; told_undone=0
  on_paper 0 0 0
  return 0
}

# What a daemon that was killed left raised, since this start of the phone. One older than v1.28
# that was killed as it wrote does not say what it had written.
heal_floor() {
  seen_core=""; seen_top=""; raised=0; put_core=""; put_top=""; of_boot=""; told_undone=0; held=0
  read -r seen_core seen_top raised put_core put_top of_boot 2>/dev/null < "$FLOOR_STATE"
  [ "$raised" = 1 ] || return
  case "$of_boot" in ''|-|"$BOOT") ;; *) raised=0; return ;; esac
  [ -n "$put_core" ] || { floor_of gpufreq_core; is_floor "$seen_core" && [ "$floor" -gt "$seen_core" ] && put_core=$floor; }
  [ -n "$put_top" ] || { floor_of gpufreq_top; is_floor "$seen_top" && [ "$floor" -gt "$seen_top" ] && put_top=$floor; }
  put_core=${put_core:-0}; put_top=${put_top:-0}
  lower_floor || return
  if [ "$gave" = 1 ]; then log "上次没来得及还原的显卡最低频率，现在已还原到 $((${seen_core:-0} / 1000000))"
  else log "上次没来得及还原的显卡最低频率，已经被系统或别的程序改过，没有动"; fi
}

is_num() { case "$1" in ''|*[!0-9]*) return 1 ;; esac; }
is_cpus() { case "$1" in ''|0|*[!0-9a-f]*|?????*) return 1 ;; esac; }

# $1: a thread, $2: when it began. Its CPUs in `has`. Fails with 1 for a thread that has ended, that is
# not iDroid's own or that took the number of another, and with 2 where it could not be told.
look_at() {
  tid=$1; start=$2; stat=""; has=""; uid=""
  read -r stat 2>/dev/null < "$PROC/$tid/stat"
  [ -n "$stat" ] || { [ -d "$PROC/$tid" ] && return 2; return 1; }
  set -- ${stat##*) }
  [ -n "$start" ] && [ "${20}" = "$start" ] || return 1
  while read -r key value _; do
    case "$key" in Uid:) uid=$value ;; Cpus_allowed:) has=$value; break ;; esac
  done 2>/dev/null < "$PROC/$tid/status"
  while :; do case "$has" in 0?*) has=${has#0} ;; *) break ;; esac; done
  [ -n "$uid" ] && [ -n "$has" ] || { [ -d "$PROC/$tid" ] && return 2; return 1; }
  [ "$uid" = "$CORES_UID" ]
}

# The loans: "thread:began:fast:saved:end" each, the end as read_clock tells it.
forget_thread() {
  rest=" "
  for p in $PLACED; do
    case "$p" in "$1":*) ;; *) rest="$rest$p " ;; esac
  done
  PLACED=$rest
}

# $1: a thread, $2: when it began, $3: the lent CPUs, $4: those before. Ends a loan. Whoever gave the
# thread others since has the say. Fails where it still has the lent ones, or may have.
take_back() {
  look_at "$1" "$2" || return $(($? - 1))  # 0: it has ended
  [ "$has" = "$3" ] || return 0
  taskset -p "$4" "$1" >/dev/null 2>&1
  look_at "$1" "$2" || return $(($? - 1))
  [ "$has" != "$3" ] && placed=$((placed + 1)) && return 0
  unplaced=$((unplaced + 1))
  return 1
}

# $1: "all", or only the loans whose time is up. One that cannot be ended is tried again in a second.
end_loans() {
  [ "$PLACED" = " " ] && return
  read_clock
  for p in $PLACED; do
    e=${p##*:}; q=${p%:*}
    [ "$1" = all ] || [ "$now" -ge "$e" ] || continue
    saved=${q##*:}; q=${q%:*}; fast=${q##*:}; q=${q%:*}
    t=${q%%:*}; at=${q#*:}
    forget_thread "$t"
    take_back "$t" "$at" "$fast" "$saved" || PLACED="$PLACED$t:$at:$fast:$saved:$((now + 100)) "
  done
}

# "p" lends, "r" ends a loan: TID FAST SAVED BEGAN END. What the thread had before comes with the word.
lend() {
  is_num "$2" && is_cpus "$3" && is_cpus "$4" && is_num "$5" && is_num "$6" || return
  if [ "$1" = r ]; then
    forget_thread "$2"
    # Not done: a loan that is over, for end_loans to try again.
    take_back "$2" "$5" "$3" "$4" || { read_clock; PLACED="$PLACED$2:$5:$3:$4:$((now + 100)) "; }
    return
  fi
  [ -e "$NO_CORES" ] && return
  read_clock
  [ "$now" -lt "$6" ] && [ $(($6 - now)) -le 1000 ] || { unplaced=$((unplaced + 1)); return; }  # late
  look_at "$2" "$5" || { unplaced=$((unplaced + 1)); return; }
  case "$has" in
    "$3") ;;
    "$4") taskset -p "$3" "$2" >/dev/null 2>&1
          look_at "$2" "$5"
          case $? in
            0) [ "$has" = "$3" ] || { unplaced=$((unplaced + 1)); return; } ;;
            1) unplaced=$((unplaced + 1)); return ;;
          esac  # not told: it may well have them, and the loan is kept
          placed=$((placed + 1)) ;;
    *) unplaced=$((unplaced + 1)); return ;;  # someone else's choice
  esac
  forget_thread "$2"
  PLACED="$PLACED$2:$5:$3:$4:$6 "
}

# A word from the pipe that asks for CPUs is done here; fails for any other.
asks_cores() {
  case "$1" in "p "*|"r "*) ;; *) return 1 ;; esac
  lend $1
  if [ $((SECONDS - cores_told)) -ge 60 ] || [ "$placed" = 1 ]; then
    cores_told=$SECONDS
    log "给 iOS 的主线程换处理器：累计 $placed 次，没换成 $unplaced 次"
  fi
  return 0
}

# Hundredths of a second since the phone started, in `now`, with no other program.
read_clock() {
  now=""
  read -r now _ 2>/dev/null < /proc/uptime
  now=${now%.*}${now#*.}
}

# $1: seconds. A word of the pipe in `word`. Where the time is up in the middle of one, mksh leaves the
# beginning in it, which waits here for the rest.
hear() {
  IFS= read -t "$1" -r word <&3
  heard=$?
  word=$part$word
  part=""
  [ "$heard" = 0 ] && return
  part=$word
  return 1
}

# The system may have been in the middle of a raise of its own when an app opened, and that be what was
# put back. Where it still stands 10 s later, untouched, it was no one's wish: the lowest seen is.
settle() {
  [ "$left_at" -gt 0 ] && [ "$raised" = 0 ] || return
  read_clock; [ $((now - left_at)) -ge 900 ] || return
  left_at=0
  floor_of gpufreq_core; [ "$floor" = "$seen_core" ] && is_floor "$core" && [ "$floor" -gt "$core" ] && set_floor gpufreq_core "$core"
  [ "$want_top" = 0 ] && return
  floor_of gpufreq_top; [ "$floor" = "$seen_top" ] && is_floor "$top" && [ "$floor" -gt "$top" ] && set_floor gpufreq_top "$top"
}

# Waits for iDroid's word and holds the floor from it to 1.5 s after the last. Once a minute at most
# it logs how often, and what the clock was before and after.
switch_floor() {
  trap '' HUP
  PLACED=" "
  trap 'lower_floor; end_loans all; exit 0' TERM INT
  trap - EXIT
  exec 3<> "$FIFO" || exit 1
  core=2147483647; top=2147483647; times=0; failed=0; told=0; left_at=0
  # What heal_floor could not undo goes on being tried.
  [ "$raised" = 1 ] || { put_core=0; put_top=0; seen_core=0; seen_top=0; told_undone=0; }
  aimed_core=0; aimed_top=0; held=0
  placed=0; unplaced=0; cores_told=0
  touch_last=0; touch_run=0; tap_last=0; tap_run=0; tap_rest=$FLOOR_REST; tap_out=0; tap_soft=0; tap_spent=-$FLOOR_PLAY; edge_end=0; tap_end=0; first_end=0; behind_end=0; half_end=0; whole=0; broke=0; purse=$FLOOR_PURSE; emptied=0; read_clock; counted_at=$now; let_go=0; caught_up=0
  part=""
  half_clock
  CORES_UID=$(stat -c %u "$FIFO" 2>/dev/null)
  note_floors
  while :; do
    end_loans
    wait_for=10; [ "$PLACED" = " " ] && [ "$raised" = 0 ] || wait_for=1
    if ! hear $wait_for; then
      [ -d "/proc/$$" ] || { end_loans all; exit 0; }  # the daemon was killed: the next one starts its own
      [ "$FIFO" -ef /proc/self/fd/3 ] || { end_loans all; exit 0; }  # another pipe stands there now: the daemon looks again
      note_floors
      lower_floor
      settle
      continue
    fi
    [ -d "/proc/$$" ] || { end_loans all; exit 0; }
    asks_cores "$word" && continue
    [ -e "$NO_FLOOR" ] && continue
    heed "$word"
    wanted || continue
    read -r before 2>/dev/null < "$DEVFREQ/gpufreq_core/cur_freq"
    note_floors
    top_wanted
    stands=0; held=0; left_at=0
    while wanted; do
      [ -e "$NO_FLOOR" ] && break
      hold_floor core "$wants" || { [ "$stands" = 0 ] && failed=$((failed + 1)); }
      stands=1
      [ "$want_top" = 0 ] || hold_floor top "$want_top"
      # By the clock: a word about CPUs neither holds the floor for longer nor ends it.
      if hear 0.1 && ! asks_cores "$word"; then heed "$word"; fi
      end_loans
      read_clock
    done
    whole=0
    read -r after 2>/dev/null < "$DEVFREQ/gpufreq_core/cur_freq"
    floor_of gpufreq_core; kept=$floor
    times=$((times + 1))
    back="还没还原成"
    lower_floor && { left_at=$now; back="已还原到 $((seen_core / 1000000))"; }
    echo "$times $failed $((${before:-0} / 1000000)) $((${after:-0} / 1000000))" > "$FLOOR_COUNT"
    if [ $((SECONDS - told)) -ge 60 ] || [ "$times" = 1 ]; then
      told=$SECONDS
      log "抬高显卡最低频率：累计 $times 次，没写成 $failed 次；最近一次 $((${before:-0} / 1000000)) -> $((${after:-0} / 1000000)) MHz（下限保持在 $((kept / 1000000))，被系统改掉后又抬回 $held 次），$back；一直在点、交还给系统 $let_go 次；画面落后、补足频率 $caught_up 次；全频用满 25 秒、先歇 $emptied 次"
    fi
  done
}

# A root shell that an app started may have that app's view of /data/data, which has no other app's
# files; iDroid's own process always sees its own.
find_fifo() {
  for FIFO in "$SWITCH_FIFO" "/proc/$IDROID_PID/root$SWITCH_FIFO"; do
    [ -p "$FIFO" ] && return
  done
  return 1
}

# Asks iDroid to tell of touches too, or no longer.
ask_touches() {
  offer="${FIFO%.fifo}.cores"
  if [ -e "$NO_CORES" ]; then rm -f "$offer"; elif [ ! -e "$offer" ]; then : 2>/dev/null > "$offer" && chmod 644 "$offer"; fi
  ask="${FIFO%.fifo}.touch"
  if [ -e "$TOUCH_TOO" ] && [ ! -e "$NO_FLOOR" ]; then
    [ -e "$ask" ] && return
    : 2>/dev/null > "$ask" && chmod 644 "$ask" && log "手指碰屏幕时也抬高显卡最低频率：已打开"
  elif [ -e "$ask" ]; then
    rm -f "$ask"
    log "手指碰屏幕时也抬高显卡最低频率：已关闭"
  fi
}

start_floor() {
  [ -n "$FLOOR_PID" ] && [ -d "/proc/$FLOOR_PID" ] && { ask_touches; return; }
  if ! find_fifo; then
    FIFO_MISSED=$((FIFO_MISSED + 1))
    [ "$FIFO_MISSED" = 10 ] && log "【提速没有启动】找不到 iDroid 的开关通知管道 $SWITCH_FIFO"
    return
  fi
  FIFO_MISSED=0
  heal_floor
  echo "0 0 0 0" > "$FLOOR_COUNT"
  switch_floor &
  FLOOR_PID=$!
  renice -n -10 -p "$FLOOR_PID" >/dev/null 2>&1
  ask_touches
  log "提速已就位 (PID $FLOOR_PID, 管道 $FIFO)"
}

stop_floor() {
  [ -n "$FLOOR_PID" ] || return
  kill "$FLOOR_PID" 2>/dev/null
  wait "$FLOOR_PID" 2>/dev/null
  FLOOR_PID=""
  # Seen through iDroid's process it is out of reach once that has ended.
  rm -f "${FIFO%.fifo}.touch" "${SWITCH_FIFO%.fifo}.touch" "/proc/1/root${SWITCH_FIFO%.fifo}.touch"
  rm -f "${FIFO%.fifo}.cores" "${SWITCH_FIFO%.fifo}.cores" "/proc/1/root${SWITCH_FIFO%.fifo}.cores"
  heal_floor
}

# The kernel's multi-generational LRU. What stood there before is kept in a file with the boot it
# belongs to, for a daemon that comes after one that was killed.
LRU_GEN="${LRU_GEN:-/sys/kernel/mm/lru_gen/enabled}"
LRU_STATE="${LRU_STATE:-/data/adb/idroid-lru.state}"
NEW_LRU="${NEW_LRU:-/data/adb/idroid-new-lru}"
OLD_RECLAIM="${OLD_RECLAIM:-/data/adb/idroid-old-reclaim}"
LRU_TRIES=0
LRU_STUCK=0

# Prints what stood there before this module, nothing where it changed nothing in this boot.
lru_before() {
  boot=""; was=""
  read -r boot was 2>/dev/null < "$LRU_STATE"
  [ -n "$was" ] && [ "$boot" = "$(read_val /proc/sys/kernel/random/boot_id)" ] && echo "$was"
}

lru_is_on() {
  gen=$(read_val "$LRU_GEN")
  [ -n "$gen" ] && [ $((gen & 1)) = 1 ]
}

undo_lru() {
  was=$(lru_before)
  [ -n "$was" ] || return
  write_val "$was" "$LRU_GEN"
  gen=$(read_val "$LRU_GEN")
  if [ $((gen & 1)) != $((was & 1)) ]; then
    [ "$LRU_STUCK" = 1 ] || log "【内存回收算法没有还原】应为 $was，现在是 $gen，之后继续试"
    LRU_STUCK=1
    return 1
  fi
  LRU_STUCK=0
  rm -f "$LRU_STATE"
  LRU_TRIES=0
  log "内存回收算法已还原为 $was"
}

# Only while iDroid is closed.
choose_lru() {
  if [ -e "$OLD_RECLAIM" ] || [ ! -e "$NEW_LRU" ]; then
    [ -e "$LRU_STATE" ] || return
    lru_has_room && undo_lru
    return
  fi
  # Something that keeps turning it off is let have its way.
  [ "$LRU_TRIES" -ge 3 ] && return
  lru_is_on && return
  [ -n "$gen" ] || { log "这个内核没有新的内存回收算法"; LRU_TRIES=9; return; }
  lru_has_room || return
  LRU_TRIES=$((LRU_TRIES + 1))
  before=$gen
  [ -n "$(lru_before)" ] || echo "$(read_val /proc/sys/kernel/random/boot_id) $before" > "$LRU_STATE"
  write_val y "$LRU_GEN"
  log "内存回收算法：$before -> $(read_val "$LRU_GEN")（第 $LRU_TRIES 次打开）"
}

# Enough free that nobody has to look for memory while the pages are moved.
lru_has_room() {
  room=$(mem_avail_kb)
  [ "${room:-0}" -ge 3145728 ]
}

choose_swappiness() {
  if [ -e "$OLD_RECLAIM" ]; then SWAPPINESS=10
  elif [ -e "$NEW_LRU" ] && lru_is_on; then SWAPPINESS=100
  else SWAPPINESS=${ORIG_SWAPPINESS:-60}; fi
}

SAVED=0
ORIG_COMPACT=""
ORIG_SWAPPINESS=""
ORIG_PAGE_CLUSTER=""
ORIG_VFS_PRESSURE=""
ORIG_WATERMARK=""
ORIG_BG_CPUS=""
ORIG_SYSBG_CPUS=""

# HyperOS's gestures of three fingers. A line for each in the file: its name and what stood there,
# "null" for one that was not set. A value that someone else has written since is left alone.
KEEP_GESTURES="${KEEP_GESTURES:-/data/adb/idroid-keep-gestures}"
GESTURE_STATE="${GESTURE_STATE:-/data/adb/idroid-gestures.state}"
GESTURES="three_gesture_horizontal_ltr three_gesture_horizontal_rtl three_gesture_long_press three_gesture_up"
setting() { settings "$@" 2>/dev/null </dev/null; }

# Whole or not at all: the file is all that knows what to put back.
keep_gestures() { printf '%s' "$1" > "$GESTURE_STATE.new" && mv -f "$GESTURE_STATE.new" "$GESTURE_STATE"; }

no_gestures() {
  [ -e "$KEEP_GESTURES" ] && return
  found=""; on=""
  for g in $GESTURES; do
    is=$(setting get system "$g") || is=""
    case "$is" in
      # Off already, or no answer: what an earlier time could not put back stays on the list.
      ''|null|none|*[!a-z_0-9]*) is=$(sed -n "s/^$g //p" "$GESTURE_STATE" 2>/dev/null); [ -n "$is" ] || continue ;;
      *) on="$on $g" ;;
    esac
    found="$found$g $is
"
  done
  [ -n "$on" ] || return
  # On paper first: a daemon killed from here on leaves the next one what to put back.
  keep_gestures "$found" || return
  off=0
  for g in $on; do
    setting put system "$g" none >/dev/null
    [ "$(setting get system "$g")" = none ] && off=$((off + 1))
  done
  [ $off = 0 ] || log "小米的三指手势已关掉 $off 个（分屏、长按区域截屏、上滑小爱），离开 iOS 时还原"
}

give_gestures() {
  [ -s "$GESTURE_STATE" ] || return 0
  left=""
  while read -r g is; do
    now_is=$(setting get system "$g") || now_is=""
    [ "$now_is" = none ] && { setting put system "$g" "$is" >/dev/null; now_is=$(setting get system "$g") || now_is=""; }
    # Neither answered nor changed: tried again.
    case "$now_is" in ''|none|*[!a-z_0-9]*) left="$left$g $is
" ;; esac
  done < "$GESTURE_STATE"
  if [ -n "$left" ]; then
    keep_gestures "$left"
    log "【小米的三指手势没有全部还原】会接着试"
    return 1
  fi
  rm -f "$GESTURE_STATE"
  log "小米的三指手势已还原"
}

save_originals() {
  [ "$SAVED" -eq 1 ] && return
  ORIG_SWAPPINESS=$(read_val /proc/sys/vm/swappiness)
  ORIG_PAGE_CLUSTER=$(read_val /proc/sys/vm/page-cluster)
  ORIG_VFS_PRESSURE=$(read_val /proc/sys/vm/vfs_cache_pressure)
  ORIG_WATERMARK=$(read_val /proc/sys/vm/watermark_scale_factor)
  ORIG_COMPACT=$(read_val /proc/sys/vm/compaction_proactiveness)
  ORIG_BG_CPUS=$(read_val /dev/cpuset/background/cpus)
  ORIG_SYSBG_CPUS=$(read_val /dev/cpuset/system-background/cpus)
  SAVED=1
}

restore_originals() {
  [ "$SAVED" -eq 0 ] && return
  place_reclaim 3ff
  [ -n "$ORIG_SWAPPINESS" ] && write_val "$ORIG_SWAPPINESS" /proc/sys/vm/swappiness
  [ -n "$ORIG_PAGE_CLUSTER" ] && write_val "$ORIG_PAGE_CLUSTER" /proc/sys/vm/page-cluster
  [ -n "$ORIG_VFS_PRESSURE" ] && write_val "$ORIG_VFS_PRESSURE" /proc/sys/vm/vfs_cache_pressure
  [ -n "$ORIG_WATERMARK" ] && write_val "$ORIG_WATERMARK" /proc/sys/vm/watermark_scale_factor
  [ -n "$ORIG_COMPACT" ] && write_val "$ORIG_COMPACT" /proc/sys/vm/compaction_proactiveness
  [ -n "$ORIG_BG_CPUS" ] && write_val "$ORIG_BG_CPUS" /dev/cpuset/background/cpus
  [ -n "$ORIG_SYSBG_CPUS" ] && write_val "$ORIG_SYSBG_CPUS" /dev/cpuset/system-background/cpus
}

is_whitelisted() {
  p="$1"
  case "$p" in
    "$PKG"|android|com.android.*|com.miui.*|com.xiaomi.*|com.qualcomm.*|com.google.android.gms*|\
    *vpn*|*clash*|*v2ray*|*nekobox*|*singbox*|*sing_box*|*mihomo*|*surfboard*|*wireguard*|*tailscale*|\
    *shadowsocks*|*kitsunebi*|*hiddify*|*inputmethod*|*keyboard*|*kernelsu*|*ksunext*|*lsposed*|*termux*)
      return 0
      ;;
  esac
  if [ -r "$WHITELIST" ]; then
    while IFS= read -r line; do
      case "$line" in
        ""|"#"*) continue ;;
      esac
      case "$p" in
        "$line"*) return 0 ;;
      esac
    done < "$WHITELIST"
  fi
  return 1
}

find_idroid_pid() {
  if [ -n "$IDROID_PID" ] && [ -r "/proc/$IDROID_PID/cmdline" ]; then
    cmd=$(tr '\0' ' ' < "/proc/$IDROID_PID/cmdline" 2>/dev/null)
    case "$cmd" in
      "$PKG"|"${PKG} "*) return 0 ;;
    esac
  fi
  IDROID_PID=""
  for p in $(pidof "$PKG" 2>/dev/null); do
    if [ -r "/proc/$p/cmdline" ]; then
      cmd=$(tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null)
      case "$cmd" in
        "$PKG"|"${PKG} "*)
          IDROID_PID="$p"
          return 0
          ;;
      esac
    fi
  done
  return 1
}

# Two apps can each hold an iOS of their own, iDroid and Tianmen. Everything here is about one of
# them, so where the other comes to the front this starts again as its daemon, in the same process.
# Not before what was done for the first is undone.
follow_front() {
  local other p
  [ "$BOOSTED" -eq 0 ] || return
  case "$PKG" in
    dev.idroid.panel) other=dev.tianmen.duo.lab ;;
    dev.tianmen.duo.lab) other=dev.idroid.panel ;;
    *) return ;;
  esac
  [ -d "/data/data/$other/files/duo/root" ] || return
  for p in $(pidof "$other" 2>/dev/null); do
    grep -qx "$p" /dev/cpuset/top-app/cgroup.procs 2>/dev/null || continue
    log "最前面是 $other，改为照看它的 iOS"
    fast_ios
    leave_boost
    trap - TERM INT EXIT
    PKG=$other exec /system/bin/sh "$0"
  done
}

is_idroid_foreground() {
  [ -z "$IDROID_PID" ] && return 1
  if [ -r /dev/cpuset/top-app/cgroup.procs ]; then
    if grep -qx "$IDROID_PID" /dev/cpuset/top-app/cgroup.procs 2>/dev/null; then
      return 0
    fi
  fi
  if [ -r /dev/cpuctl/top-app/cgroup.procs ]; then
    if grep -qx "$IDROID_PID" /dev/cpuctl/top-app/cgroup.procs 2>/dev/null; then
      return 0
    fi
  fi
  return 1
}

protect_idroid_children() {
  [ -z "$IDROID_PID" ] && return
  uid=$(awk '/^Uid:/ {print $2; exit}' "/proc/$IDROID_PID/status" 2>/dev/null)
  [ -z "$uid" ] && return
  # One grep reads every status file and passes over a process that ends meanwhile: an awk for
  # each process, over a thousand each time, kept a core busy for seconds while iOS wanted all ten.
  for pid in $(grep -H '^Uid:' /proc/[0-9]*/status 2>/dev/null |
      awk -v uid="$uid" '$2 == uid {split($1, p, "/"); print p[3]}'); do
    [ "$pid" = "$IDROID_PID" ] && continue
    adj=""
    IFS= read -r adj 2>/dev/null < "/proc/$pid/oom_score_adj"
    if [ -n "$adj" ] && [ "$adj" -gt -100 ] 2>/dev/null; then
      write_val "-100" "/proc/$pid/oom_score_adj"
    fi
  done
}

# $1: a mask of CPUs for the kernel's reclaim threads. They keep eight of the ten: enough not to make
# an allocation wait for them.
place_reclaim() {
  for p in $(pgrep -x 'kswapd0|kcompactd0|zram_copy_worker' 2>/dev/null); do
    taskset -p "$1" "$p" >/dev/null 2>&1
  done
}

# HyperOS gives kswapd0 all CPUs back now and then.
hold_reclaim() {
  [ -n "$KSWAPD" ] || KSWAPD=$(pgrep -x kswapd0 2>/dev/null | head -n 1)
  while read -r key value; do
    [ "$key" = "Cpus_allowed_list:" ] || continue
    [ "$value" = "0-7" ] || place_reclaim ff
    break
  done 2>/dev/null < "/proc/${KSWAPD:-0}/status"
}
KSWAPD=""

# To the app, whose children inherit it, and to a GPU host that runs already.
allow_realtime() {
  [ -e /data/adb/idroid-no-rt ] && return
  for p in "$IDROID_PID" $(pidof libgpuhost.so 2>/dev/null); do
    [ -r "/proc/$p/limits" ] || continue
    grep -q '^Max realtime priority *[1-9]' "/proc/$p/limits" && continue
    toybox ulimit -P "$p" -r 1 >/dev/null 2>&1
    if grep -q '^Max realtime priority *[1-9]' "/proc/$p/limits"; then
      log "已允许进程 $p 使用最低一档实时优先级"
    elif [ -z "$RT_FAILED" ]; then
      RT_FAILED=1
      log "这个系统不让设置实时优先级，画面线程保持普通优先级"
    fi
  done
}
RT_FAILED=""

HOST_PID=""
watch_gpu_host() {
  now=$(pidof libgpuhost.so 2>/dev/null)
  now=${now%% *}
  if [ -n "$HOST_PID" ] && [ "$now" != "$HOST_PID" ] && [ ! -d "/proc/$HOST_PID" ]; then
    log "显卡进程 $HOST_PID 结束了（它的 oom_score_adj 是 ${HOST_ADJ:-未知}，新的: ${now:-没有}）"
    logcat -b events -d -t 400 2>/dev/null | grep -E 'am_kill|am_proc_died|lmk' | grep -F "$PKG" | tail -n 5 |
      while IFS= read -r line; do log "  $line"; done
  fi
  HOST_PID="$now"
  [ -n "$now" ] && HOST_ADJ=$(read_val "/proc/$now/oom_score_adj")
}

# iOS's shared libraries. The program is iDroid's own; its files are looked at through iDroid's process,
# for a root shell may not see them.
HOLD_LOG="/data/local/tmp/idroid-hold.log"
HOLD_LIST="/data/adb/idroid-hold.list"
HOLD_DIR="files/duo/root/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"
HOLD_PIDFILE="${HOLD_PIDFILE:-/data/local/tmp/idroid-hold.pid}"
HOLD_PID=""
HOLD_FOR=""
# What a daemon that was killed left. The number may be another program's by now.
heal_hold() {
  old=$(read_val "$HOLD_PIDFILE")
  [ -n "$old" ] || return
  tr '\0' ' ' 2>/dev/null < "/proc/$old/cmdline" | grep -q -e ' --hold-cache ' && kill "$old" 2>/dev/null &&
    log "上次没来得及结束的公共库常驻程序 $old，现在已结束"
  rm -f "$HOLD_PIDFILE"
}

start_hold() {
  [ -n "$HOLD_PID" ] && [ -d "/proc/$HOLD_PID" ] && return
  if [ "$HOLD_FOR" = "$IDROID_PID" ]; then  # tried with this iDroid: once is enough
    [ -n "$HOLD_PID" ] && log "【公共库常驻内存自己结束了】原因看 $HOLD_LOG"
    HOLD_PID=""
    return
  fi
  # It lies beside the GPU host, which goes by its own name; a guest process goes by its iOS one.
  p=$(pidof libgpuhost.so 2>/dev/null)
  exe=$(readlink "/proc/${p%% *}/exe" 2>/dev/null)
  exe="${exe%/*}/libikernel.so"
  [ -x "$exe" ] || return
  HOLD_PID=""; HOLD_FOR="$IDROID_PID"
  mib=$(read_val /data/adb/idroid-hold-mib)
  case "$mib" in ''|*[!0-9]*) mib=384 ;; esac
  [ "$mib" -gt 0 ] || { log "iOS 公共库常驻内存：已关闭"; return; }
  # An older iDroid does not know the word, and would start as if it had been given a program.
  grep -q -a -e '--hold-cache' "$exe" 2>/dev/null || { log "这个版本的 iDroid 没有公共库常驻内存功能"; return; }
  for dir in "/data/data/$PKG/$HOLD_DIR" "/proc/$IDROID_PID/root/data/data/$PKG/$HOLD_DIR"; do
    [ -d "$dir" ] && break
    dir=""
  done
  [ -n "$dir" ] || { log "【公共库常驻内存没有启动】找不到 iOS 公共库目录"; return; }
  echo "== $(date '+%m-%d %H:%M:%S') PID $IDROID_PID 上限 $mib MiB" >> "$HOLD_LOG"
  "$exe" --hold-cache "$dir" "$mib" "$HOLD_LIST" "$IDROID_PID" >> "$HOLD_LOG" 2>&1 &
  HOLD_PID=$!
  echo "$HOLD_PID" > "$HOLD_PIDFILE"
  log "iOS 公共库常驻内存：已启动 (PID $HOLD_PID，上限 $mib MiB)"
}

stop_hold() {
  [ -n "$HOLD_PID" ] && kill "$HOLD_PID" 2>/dev/null
  HOLD_PID=""; HOLD_FOR=""
  rm -f "$HOLD_PIDFILE"
}

# iOS in a group of its own. Android ends an app with everything in the cgroup uid_U/pid_APP (AOSP's
# killProcessGroup), and iOS's processes begin there as the app's children: whatever ended the app
# ended iOS, and the next visit booted it anew. In uid_U/ios they stay, and iDroid goes on with the
# system it finds. Three things that ending the app did are then this module's to do: iOS ends at once
# where the app was force-stopped, soon where memory stays short, and two hours after the app. (Where
# iDroid is opened again before the first is seen, it ends that iOS itself: BootRecord.)
# Not with a file /data/adb/idroid-no-own-group.
CGROUP="${CGROUP:-/sys/fs/cgroup}"
CPUCTL="${CPUCTL:-/dev/cpuctl}"
NO_OWN="${NO_OWN:-/data/adb/idroid-no-own-group}"
AWAY_FULL="${AWAY_FULL:-/data/adb/idroid-away-full}"
SHORT_KB=1048576      # 1 GiB: Android ends apps to get memory, and without the app this is one.
SHORT_TICKS=5         # ticks in a row: a camera that opens takes that much for a moment
GONE_LONGEST=3600     # ticks
ENDING="${ENDING:-/data/data/$PKG/files/duo/ios.ending}"
OWN=""                # the group's directory
OWN_FAILED=0
GONE=0                # ticks without the app while iOS runs
SHORT=0

# $1: a process, $2: "" for the v2 hierarchy or a v1 controller. Its group, in `group`.
group_of() {
  group=""
  while IFS= read -r line; do
    case "$line" in
      0::*) [ -z "$2" ] && group=${line#0::} ;;
      *:"$2":*|*:"$2",*|*,"$2":*|*,"$2",*) [ -n "$2" ] && group=/${line#*:*:/} ;;
    esac
  done 2>/dev/null < "$PROC/$1/cgroup"
  [ -n "$group" ]
}

is_ios_program() {
  case "$(readlink "$PROC/$1/exe" 2>/dev/null)" in
    */libikernel.so*|*/libgpuhost.so*|*/libreims_vgpu_compile.so*|*/libidroidrelay.so*) ;;
    *) return 1 ;;
  esac
}

populated() {
  [ -n "$1" ] || return 1
  while read -r key value; do
    [ "$key" = populated ] && { [ "$value" = 1 ]; return; }
  done 2>/dev/null < "$1/cgroup.events"
  return 1
}

# At every look: a new boot of iOS begins in the app's group again. Once its first processes have
# moved, those they start are in the new one from the beginning.
own_group() {
  [ -e "$NO_OWN" ] && return
  [ "$OWN_FAILED" -ge 5 ] && return
  group_of "$IDROID_PID" || return
  case "$group" in */uid_[0-9]*/pid_"$IDROID_PID") ;; *) return ;; esac
  from="$CGROUP$group"
  OWN="${from%/pid_*}/ios"
  moved=0; stuck=0
  while read -r p; do
    [ "$p" = "$IDROID_PID" ] && continue
    is_ios_program "$p" || continue
    if [ ! -d "$OWN" ] && ! mkdir "$OWN" 2>/dev/null; then
      OWN_FAILED=5
      log "【iOS 没有自己的进程组】建不了 $OWN，应用被结束时 iOS 仍会一起结束"
      OWN=""
      return
    fi
    echo "$p" 2>/dev/null > "$OWN/cgroup.procs"
    if group_of "$p" && [ "$CGROUP$group" = "$OWN" ]; then moved=$((moved + 1))
    elif is_ios_program "$p"; then stuck=1; fi  # (one that is ending has no program any more)
  done 2>/dev/null < "$from/cgroup.procs"
  [ "$moved" -gt 0 ] && log "iOS 有了自己的进程组：移入 $moved 个进程（$OWN）"
  if [ "$stuck" = 0 ]; then OWN_FAILED=0; else
    OWN_FAILED=$((OWN_FAILED + 1))
    [ "$OWN_FAILED" = 5 ] && log "【iOS 没有自己的进程组】进程移不过去，应用被结束时 iOS 仍会一起结束"
  fi
}

find_own() {
  for OWN in "$CGROUP"/apps/uid_*/ios "$CGROUP"/uid_*/ios; do
    [ -d "$OWN" ] && return
  done
  OWN=""
}

# $1: why. The GPU's host writes its caches first, as when iDroid ends it. An iDroid that is opened
# now waits for the file to go (SessionLog.awaitModule); one that was here before it keeps its iOS.
end_ios() {
  echo $$ 2>/dev/null > "$ENDING"
  if find_idroid_pid; then
    rm -f "$ENDING"
    GONE=0; SHORT=0
    log "不结束 iOS：iDroid 刚刚又打开了"
    return
  fi
  log "结束 iOS：$1"
  hosts=""
  while read -r p; do
    case "$(readlink "$PROC/$p/exe" 2>/dev/null)" in */libgpuhost.so*) hosts="$hosts $p"; kill -TERM "$p" 2>/dev/null ;; esac
  done 2>/dev/null < "$OWN/cgroup.procs"
  n=0
  for p in $hosts; do
    while [ -d "$PROC/$p" ] && [ "$n" -lt 30 ]; do sleep 0.1; n=$((n + 1)); done
  done
  echo 1 2>/dev/null > "$OWN/cgroup.kill" || while read -r p; do kill -KILL "$p" 2>/dev/null; done 2>/dev/null < "$OWN/cgroup.procs"
  n=0
  while populated "$OWN" && [ "$n" -lt 20 ]; do sleep 0.1; n=$((n + 1)); done
  rm -f "$ENDING"
  [ "$SLOW" = 1 ] && exec 4>&-
  GONE=0; SHORT=0; SLOW=0
}

# With no iDroid process: whether iOS stays for it to come back to.
mind_ios() {
  populated "$OWN" || { GONE=0; SHORT=0; [ "$SLOW" = 1 ] && fast_ios; return; }
  GONE=$((GONE + 1))
  if [ "$GONE" = 1 ]; then
    log "iDroid 应用进程没了，iOS 还在。原因：$(dumpsys activity exit-info "$PKG" 2>/dev/null | grep -m 1 -o 'reason=.*' | cut -c 1-120)"
  fi
  if [ "$GONE" -le 3 ] || [ $((GONE % 15)) = 0 ]; then
    case "$(dumpsys package "$PKG" 2>/dev/null | grep -m 1 '^ *User 0:' | grep -o ' stopped=[a-z]*')" in
      *true) end_ios "应用被强行停止"; return ;;
    esac
  fi
  avail=$(mem_avail_kb)
  if [ -n "$avail" ] && [ "$avail" -lt "$SHORT_KB" ]; then SHORT=$((SHORT + 1)); else SHORT=0; fi
  [ "$SHORT" -ge "$SHORT_TICKS" ] && { end_ios "应用已被系统结束，而且可用内存只有 $((avail / 1024)) MiB"; return; }
  [ "$GONE" -ge "$GONE_LONGEST" ] && end_ios "应用结束已有 2 小时，没有再打开"
}

# While something else is in front, iOS goes on with a cap on how much of a CPU a thread seems to
# need: Android then keeps it on slow CPUs and slow clocks. Its threads' CPUs stay as they are, for
# iOS puts back what it read of them, and what it read under a limit would then stay for good.
# Not with a file /data/adb/idroid-away-full.
AWAY_CAP=25           # percent; 50 where iOS is to be heard out of sight
SLOW_AFTER=15         # ticks
SLOW=0
SLOW_FAILED=0
NAP_FIFO="${NAP_FIFO:-/data/local/tmp/idroid-nap.fifo}"  # nobody writes to it: a sleep with no program
AWAY_AT=0; AWAY_CPU=0

ios_cpu() { awk '/^usage_usec/ {printf "%d", $2 / 1000000; exit}' "$OWN/cpu.stat" 2>/dev/null; }

# Only with the cpu controller in a hierarchy of its own: in the common one the group for the CPU
# would take the processes from iOS's own.
slow_ios() {
  [ "$SLOW" = 1 ] || [ "$SLOW_FAILED" = 1 ] || [ -e "$AWAY_FULL" ] || ! populated "$OWN" && return
  first=""
  read -r first 2>/dev/null < "$OWN/cgroup.procs"
  [ -n "$first" ] || return
  g="$CPUCTL/idroid-away"
  [ -p "$NAP_FIFO" ] || mkfifo "$NAP_FIFO" 2>/dev/null
  if ! group_of "$first" cpu || [ ! -d "$CPUCTL/top-app" ] || [ ! -p "$NAP_FIFO" ] ||
      { [ ! -d "$g" ] && ! mkdir "$g" 2>/dev/null; } || ! write_val "$AWAY_CAP" "$g/cpu.uclamp.max"; then
    [ -d "/proc/$first" ] || return  # it has just ended: at the next look
    SLOW_FAILED=1
    log "【回到安卓后 iOS 不会放慢】这个系统没有需要的接口（$(tr '\n' ' ' < "/proc/$first/cgroup")）"
    return
  fi
  cap=$AWAY_CAP
  for p in "/data/data/$PKG" "$PROC/${IDROID_PID:-1}/root/data/data/$PKG"; do
    grep -q 'name="background-audio" value="true"' "$p/shared_prefs/panel.xml" 2>/dev/null && cap=50 && break
  done
  write_val "$cap" "$g/cpu.uclamp.max"
  write_val 512 "$g/cpu.shares"
  while read -r p; do echo "$p" 2>/dev/null > "$g/cgroup.procs"; done 2>/dev/null < "$OWN/cgroup.procs"
  exec 4<> "$NAP_FIFO"
  SLOW=1
  AWAY_AT=$SECONDS; AWAY_CPU=$(ios_cpu)
  log "回到安卓后 iOS 放慢（原来在 $group，用量上限 $cap%）"
}

# The cap goes first, with one write; the processes follow, to the group of what is in front: they are
# in it from their start and stay when iDroid is left (V2.0.8_DIAG), so with no daemon all is as it was.
fast_ios() {
  g="$CPUCTL/idroid-away"
  [ -d "$g" ] || return
  write_val max "$g/cpu.uclamp.max"
  write_val 1024 "$g/cpu.shares"
  for pass in 1 2 3; do
    left=0
    while read -r p; do
      left=1
      echo "$p" 2>/dev/null > "$CPUCTL/top-app/cgroup.procs"
    done 2>/dev/null < "$g/cgroup.procs"
    [ "$left" = 0 ] && break
  done
  if [ "$SLOW" = 1 ]; then
    exec 4>&-
    SLOW=0
    used=$(ios_cpu)
    log "iOS 恢复全速。放慢了 $((SECONDS - AWAY_AT)) 秒，期间用了 $((${used:-0} - ${AWAY_CPU:-0})) 秒处理器"
  fi
}

# Between two looks. A slowed iOS is to be fast again as soon as it is in front, also with an iDroid
# that has just been started.
nap() {
  [ "$SLOW" = 1 ] || { sleep 2; return; }
  n=0
  while [ "$n" -lt 8 ]; do
    read -t 0.25 -r word <&4
    [ -n "$IDROID_PID" ] || [ $((n % 2)) = 1 ] || find_idroid_pid
    [ -n "$IDROID_PID" ] && group_of "$IDROID_PID" cpuset && [ "$group" = /top-app ] && { fast_ios; AWAY_TICKS=0; return; }
    n=$((n + 1))
  done
}

apply_xring_tuning() {
  place_reclaim ff
  choose_swappiness
  write_val "$SWAPPINESS" /proc/sys/vm/swappiness
  write_val "0" /proc/sys/vm/page-cluster
  write_val "0" /proc/sys/vm/compaction_proactiveness
  write_val "60" /proc/sys/vm/vfs_cache_pressure
  # Raised only: HyperOS may keep it higher.
  if [ -n "$ORIG_WATERMARK" ] && [ "$ORIG_WATERMARK" -lt 60 ] 2>/dev/null; then
    write_val "60" /proc/sys/vm/watermark_scale_factor
  fi
  # Confine background Android tasks to XRING O3 E-cores (0-3)
  write_val "0-3" /dev/cpuset/background/cpus
  write_val "0-3" /dev/cpuset/system-background/cpus
  write_val "0-9" /dev/cpuset/top-app/cpus
}

NO_PRIORITY=/data/adb/idroid-no-memory-priority
LOW_SAMPLES=0
PRIORITY_WAIT=0
# The system's cgroup2 has memory_recursiveprot. A leaf alone has no effective
# low protection if its ancestors have none. Touch only a zero baseline, use
# the same budget at all three levels, and never raise memory.min or set a cap.
LOW_FILE=/dev/idroid-memory-low
LOW_BLOCKED=0
rm -f "$LOW_FILE.blocked"
LOW_LAST=0

release_low() {
  local number old next base file value left
  [ -s "$LOW_FILE" ] || return 0
  read -r number old next < "$LOW_FILE" || return 1
  case "$number:$old:$next" in *[!0-9:]*|:*|*::|*:) return 1;; esac
  base="$CGROUP/apps/uid_$number"
  left=0
  for file in "$CGROUP/apps/memory.low" "$base/memory.low" "$base/ios/memory.low"; do
    [ -e "$file" ] || continue
    IFS= read -r value < "$file" || { left=1; continue; }
    # Another writer's value is never ours to undo.
    [ "$value" = 0 ] && continue
    if [ "$value" != "$old" ] && [ "$value" != "$next" ]; then LOW_BLOCKED=1; echo "$$" > "$LOW_FILE.blocked"; continue; fi
    echo 0 > "$file" && IFS= read -r value < "$file" && [ "$value" = 0 ] || left=1
  done
  [ "$left" = 0 ] || { log "内存保护还原未完成，将重试"; return 1; }
  rm -f "$LOW_FILE" || return 1
  LOW_LAST=0
}

protect_memory() {
  local base number value file current avail target prev a b c stall cold stamp unused
  if [ -e "$NO_PRIORITY" ] || [ -e "$NO_OWN" ] || [ "$LOW_BLOCKED" = 1 ] ||
     [ ! -r "$OWN/memory.current" ] || ! is_idroid_foreground; then
    LOW_STALLED=0 LOW_MISSING=0 LOW_TIME= LOW_TOTAL=
    release_low
    return
  fi
  base=${OWN%/ios}
  number=${base##*/uid_}
  case "$number" in ''|*[!0-9]*) release_low; return;; esac
  [ "$OWN" = "$CGROUP/apps/uid_$number/ios" ] || { release_low; return; }
  IFS= read -r current < "$OWN/memory.current" || { release_low; return; }
  avail=$(mem_avail_kb)
  case "$current:$avail" in *[!0-9:]*|:*|*:) release_low; return;; esac
  # MemAvailable includes reclaimable files. Under heavy reclaim stalls
  # temporarily let Android reclaim even protected pages. Hysteresis avoids
  # restoring the full budget on the first dip. Tolerate two missing samples before falling back.
  # full total is cumulative microseconds. Use awk, not 32-bit shell
  # arithmetic. Ignore resets, implausible deltas and stale intervals.
  stamp=
  if [ -r "$PROC/uptime" ]; then read -r stamp unused < "$PROC/uptime" || stamp=; fi
  set -- $(awk -v t="$stamp" -v last="${LOW_TIME:-}" -v old="${LOW_TOTAL:-}" '
    $1=="full" && $2 ~ /^avg10=[0-9]+[.][0-9]+$/ {
      split($2,a,"="); level=a[2]+0>=10 ? 2 : a[2]+0>=2 ? 1 : 0
      for (i=3;i<=NF;i++) if ($i ~ /^total=[0-9]+$/) total=substr($i,7)
      dt=t-last; us=total-old
      if (old!="" && total!="" && last!="" && dt>=1 && dt<=6 &&
          level!=2 && us>=dt*150000 && us<=dt*1010000) level=3
      print level,total; exit
    }' "$PROC/pressure/memory" 2>/dev/null)
  stall=${1:-}; LOW_TOTAL=${2:-}; LOW_TIME=$stamp
  case "$stall" in
    2|3) # State 1 releases all protection; 2 caps only. Never upgrade
         # a released group during another burst before full avg10 < 2.
       if [ "$stall" = 2 ] || [ "${LOW_STALLED:-0}" = 1 ]; then
         LOW_STALLED=1
       else
         LOW_STALLED=2
       fi
       LOW_MISSING=0
       # Never open an app-controlled path as root. A lost update expires
       # after ten seconds. No polling process and no writes while healthy.
       if [ "$PROC" = /proc ]; then
         /system/bin/run-as "$PKG" /system/bin/touch files/duo/.xring-pressure 2>/dev/null || :
       fi;;
    1) LOW_MISSING=0;;
    0) LOW_STALLED=0; LOW_MISSING=0;;
    *) if [ "${LOW_STALLED:-0}" != 0 ]; then
         LOW_MISSING=$((${LOW_MISSING:-0} + 1))
         if [ "$LOW_MISSING" -ge 3 ]; then LOW_STALLED=0; LOW_MISSING=0; fi
       fi;;
  esac
  if [ "${LOW_STALLED:-0}" = 1 ]; then release_low; return; fi
  # Android mksh arithmetic can be 32-bit. Use awk for byte counts.
  # Discount cold file pages from the soft budget as headroom falls
  # from 4 to 2 GiB. Keep anonymous, shared and active pages in the estimate.
  # This changes the group budget only, not which pages the kernel reclaims.
  cold=0
  if [ "$avail" -lt 4194304 ] && [ -r "$OWN/memory.stat" ]; then
    cold=$(awk '$1=="inactive_file" && $2 ~ /^[0-9]+$/ {print $2; exit}' "$OWN/memory.stat" 2>/dev/null)
  fi
  target=$(awk -v n="$current" -v free="$avail" -v cold="$cold" -v state="${LOW_STALLED:-0}" 'BEGIN {
    if (free < 1048576) exit
    cap = free < 2097152 ? 32 : 96
    if (state==2) cap = free >= 3145728 ? 48 : 32
    # A nearly fully protected 6 GiB group can displace other apps while
    # the 10 s PSI average still looks calm. Above 4 GiB leave half of
    # the excess outside memory.low. Fade out between 4 and 5 GiB available.
    # Take the tighter budget, never charge the cold-file discount twice.
    envelope = n
    if (n > 4294967296 && free < 5242880) {
      fraction = free <= 4194304 ? 1 : (5242880 - free) / 1048576
      envelope -= (n - 4294967296) * 0.5 * fraction
    }
    if (cold+0 > n) cold = n
    if (cold+0 > 0)
      n -= cold * (free <= 2097152 ? 1 : (4194304 - free) / 2097152)
    if (n > envelope) n = envelope
    units = int(n / 67108864)
    if (units > 0) printf "%.0f", (units < cap ? units : cap) * 67108864
  }')
  [ -n "$target" ] || { release_low; return; }
  prev=$LOW_LAST
  if [ -s "$LOW_FILE" ]; then
    read -r a b c < "$LOW_FILE" || return
    if [ "$a" != "$number" ] || [ "$c" != "$prev" ]; then release_low; return; fi
  elif [ "$prev" != 0 ]; then
    LOW_BLOCKED=1; echo "$$" > "$LOW_FILE.blocked"
    return
  fi
  for file in "$OWN/memory.low" "$base/memory.low" "$CGROUP/apps/memory.low"; do
    if [ ! -w "$file" ] || ! IFS= read -r value < "$file" || [ "$value" != "$prev" ]; then
      LOW_BLOCKED=1; echo "$$" > "$LOW_FILE.blocked"
      release_low
      log "内存保护跳过：已有其他设置或不可写"
      return
    fi
  done
  [ "$prev" != "$target" ] || return
  # Journal before changing anything. /dev is per boot. A restarted daemon
  # can undo even a partial transition without remembering any path from disk.
  (umask 077; echo "$number $prev $target" > "$LOW_FILE.new") && mv -f "$LOW_FILE.new" "$LOW_FILE" || return
  for file in "$OWN/memory.low" "$base/memory.low" "$CGROUP/apps/memory.low"; do
    if ! IFS= read -r value < "$file" || [ "$value" != "$prev" ] ||
       ! echo "$target" > "$file" || ! IFS= read -r value < "$file" || [ "$value" != "$target" ]; then
      LOW_BLOCKED=1; echo "$$" > "$LOW_FILE.blocked"
      release_low
      log "内存保护未生效，已请求还原"
      return
    fi
  done
  [ "$prev" != 0 ] || log "iOS 动态内存保护开启，当前 $target 字节"
  LOW_LAST=$target
}

# Recheck only cached third-party processes under sustained pressure. Never keep
# sweeping to meet the launch target: most of the RAM is meant to be used by iOS.
memory_priority() {
  local free_now keep_now installed_now ime_now candidates name_now pid_now adj_now
  local seen_now asked_now row_now
  if [ -e "$NO_PRIORITY" ]; then LOW_SAMPLES=0; return; fi
  free_now=$(mem_avail_kb)
  case "$free_now" in ''|*[!0-9]*) LOW_SAMPLES=0; return;; esac
  # Do not let a long moderate-pressure cooldown delay an emergency.
  if [ "$free_now" -lt 2097152 ] && [ "${WAS_URGENT:-0}" = 0 ]; then
    PRIORITY_WAIT=0
    EMPTY_SCANS=0
  fi
  if [ "$free_now" -lt 2097152 ]; then WAS_URGENT=1
  elif [ "$free_now" -ge 2621440 ]; then WAS_URGENT=0
  fi
  # A second drop inside the hysteresis band must not inherit a long idle wait.
  if [ "$free_now" -lt 2097152 ] && [ "$PRIORITY_WAIT" -gt 6 ]; then PRIORITY_WAIT=6; fi
  if [ "$free_now" -le 1572864 ]; then
    if [ "${WAS_CRITICAL:-0}" = 0 ]; then PRIORITY_WAIT=0; LOW_SAMPLES=0; fi
    WAS_CRITICAL=1
  elif [ "$free_now" -ge 2097152 ]; then
    WAS_CRITICAL=0
  fi
  if [ "$PRIORITY_WAIT" -gt 0 ]; then PRIORITY_WAIT=$((PRIORITY_WAIT - 1)); return; fi
  if [ "$free_now" -ge 4194304 ]; then LOW_SAMPLES=0; EMPTY_SCANS=0; return; fi
  # A busy 16 GiB phone can sit below 4 GiB with no reclaim stalls.
  # Require >=1% stall time over 10 seconds unless below the emergency floor.
  if [ "$free_now" -ge 2097152 ] && ! awk '
    $1=="some" && $2 ~ /^avg10=[0-9]+[.][0-9]+$/ {split($2,a,"="); high=(a[2]+0>=1)}
    END {exit !high}' "$PROC/pressure/memory" 2>/dev/null; then
    LOW_SAMPLES=0
    return
  fi
  LOW_SAMPLES=$((LOW_SAMPLES + 1))
  [ "$LOW_SAMPLES" -ge 2 ] || return
  LOW_SAMPLES=0
  if [ "$free_now" -lt 2097152 ]; then PRIORITY_WAIT=2; else PRIORITY_WAIT=6; fi
  keep_now=$(apps_to_keep) || return
  ime_now=$(settings get secure default_input_method 2>/dev/null) || return
  case "$ime_now" in */*) ime_now=${ime_now%%/*};; *) return;; esac
  installed_now=$(pm list packages -3 --user current 2>/dev/null | sed -n 's/^package://p')
  [ -n "$installed_now" ] || return
  # Ask Android to release cached packages only. It decides if they are still safe
  # to kill. No force-stop, no changed launch state and no signals sent to PIDs.
  candidates=$(ps -A -o PID,NAME 2>/dev/null | awk '$1 ~ /^[0-9]+$/ && $2 ~ /^[A-Za-z][A-Za-z0-9_.]*$/ {print $1 ":" $2}')
  asked_now=0
  seen_now=" "
  for row_now in $candidates; do
    name_now=${row_now#*:}
    pid_now=${row_now%%:*}
    case "$seen_now" in *" $name_now "*) continue;; esac
    [ "$name_now" != "$ime_now" ] || continue
    adj_now=
    IFS= read -r adj_now 2>/dev/null < "$PROC/$pid_now/oom_score_adj" || continue
    [ "$adj_now" -ge 900 ] 2>/dev/null && [ "$adj_now" -le 999 ] || continue
    is_whitelisted "$name_now" && continue
    printf '%s\n' "$installed_now" | grep -qxF "$name_now" || continue
    printf '%s\n' "$keep_now" | grep -qxF "$name_now" && continue
    is_idroid_foreground || break
    [ "$(mem_avail_kb)" -lt 4194304 ] 2>/dev/null || break
    seen_now="$seen_now$name_now "
    am kill --user current "$name_now" >/dev/null 2>&1
    asked_now=$((asked_now + 1))
    [ "$asked_now" -lt 4 ] || break
  done
  if [ "$asked_now" -eq 0 ]; then
    EMPTY_SCANS=$((${EMPTY_SCANS:-0} + 1))
    if [ "$EMPTY_SCANS" -ge 2 ]; then
      if [ "$free_now" -lt 2097152 ]; then PRIORITY_WAIT=6; else PRIORITY_WAIT=14; fi
    fi
  else
    EMPTY_SCANS=0
  fi
  log "内存让路：请求安卓释放 $asked_now 个缓存应用，可用 $free_now -> $(mem_avail_kb) KiB"
}

reclaim_ram_once_for_pid() {
  # Only reclaim once per new iDroid process launch (NEVER on Control Center / notification resume,
  # and NEVER drop_caches which would evict iOS's hot dyld_shared_cache!).
  [ "$RECLAIMED_PID" = "$IDROID_PID" ] && return
  is_idroid_foreground || return
  RECLAIMED_PID="$IDROID_PID"
  # No global kill-all or per-PID shell sweep. memory_priority handles
  # remaining cached apps in bounded batches under sustained pressure.
  stop_android_apps
  STOPPED=1
}

# The installed apps not to stop: those that Android, Root or iOS's own network need. By what they
# do and not by name where Android says it: a VPN that runs, accessibility, and the
# holders of the phone, SMS and Home roles. Fails where Android does not answer, to stop nothing.
apps_to_keep() {
  services=$(dumpsys -t 2 activity services 2>/dev/null) || return 1
  case "$services" in
    *"ServiceRecord{"*) ;;
    *) return 1 ;;
  esac
  printf '%s\n' "$services" | awk '
    /ServiceRecord\{/ {
      pkg = ""
      for (i = 1; i <= NF; i++) if ($i ~ /^[A-Za-z0-9_.]+\/[A-Za-z0-9_.$]+/) { pkg = $i; sub("/.*", "", pkg); break }
    }
    /BIND_(VPN_SERVICE|ACCESSIBILITY_SERVICE)/ { if (pkg != "") print pkg }'
  for role in DIALER SMS HOME; do
    cmd role get-role-holders "android.app.role.$role" 2>/dev/null
  done
  settings get secure enabled_accessibility_services 2>/dev/null | tr ':' '\n' | sed 's#/.*##'
  settings get secure always_on_vpn_app 2>/dev/null
  # Root's and the shells this module and the tests are run from.
  printf '%s\n' "$PKG" dev.tianmen.duo.lab com.dsharnessmobile.shell io.github.ccch1mneyyy.dsh_app dev.dsh.widget me.weishu.kernelsu com.rifsxd.ksunext \
    com.termux moe.shizuku.privileged.api org.lsposed.manager
  [ -r "$KEEPLIST" ] && grep -v '^#' "$KEEPLIST"
  return 0
}

# Stops the apps the user installed that have a process: iOS has its own of each. Never one of the
# system's (the phone, messages, alarms). `am stop-app` is what swiping an app away does: its alarms
# and jobs stay, unlike after force-stop, so it can still wake up by itself later.
# The keyboard goes too, one of the system's as well: iOS has its own, it stays the chosen one, and
# Android starts it again at the next text field.
stop_android_apps() {
  local began clock unused
  is_idroid_foreground || return
  read -r began unused < /proc/uptime || return
  if ! timeout 2 am help 2>&1 | grep -q 'stop-app'; then
    log "这个系统没有 am stop-app，不停安卓应用"
    return
  fi
  keep=$(apps_to_keep) || { log "查不到需要保留的应用，这次一个都不停"; return; }
  installed=$(timeout 2 pm list packages -3 --user current 2>/dev/null) || return
  installed=$(printf '%s\n' "$installed" | sed -n 's/^package://p')
  ime=$(timeout 2 settings get secure default_input_method 2>/dev/null) || return
  case "$ime" in
    */*) ime=${ime%%/*}; installed="$installed
$ime" ;;
    *) ime="" ;;
  esac
  before=$(mem_avail_kb)
  stopped=0
  for app in $(ps -A -o NAME 2>/dev/null | sed 's/:.*//' | sort -u); do
    printf '%s\n' "$installed" | grep -qxF "$app" || continue
    printf '%s\n' "$keep" | grep -qxF "$app" && continue
    case "$app" in
      com.termux.*) continue ;;
    esac
    read -r clock unused < /proc/uptime || break
    [ "$((${clock%%.*} - ${began%%.*}))" -lt 5 ] || break
    is_idroid_foreground || break
    case " $FORCE_APPS " in
      *" $app "*)
        # Noted first, so that a daemon that dies here leaves it to the next one to undo.
        grep -qxF "$app" "$FORCED" 2>/dev/null || printf '%s\n' "$app" >> "$FORCED"
        timeout 2 am force-stop --user current "$app" >/dev/null 2>&1 && stopped=$((stopped + 1))
        continue
        ;;
    esac
    timeout 2 am stop-app --user current "$app" >/dev/null 2>&1 && stopped=$((stopped + 1))
  done
  log "已停止 ${stopped} 个安卓应用，可用内存 $(kb_to_gb "$before") GB -> $(kb_to_gb "$(mem_avail_kb)") GB"
}

# Lets the force-stopped apps start by themselves again, as before iOS. Where Android has no
# `pm unstop`, opening the app does it.
allow_forced_apps() {
  [ -s "$FORCED" ] || return
  while IFS= read -r app; do
    [ -n "$app" ] || continue
    if pm unstop "$app" </dev/null >/dev/null 2>&1; then
      log "已允许 $app 重新自启"
    else
      log "$app 要手动打开一次才会恢复后台"
    fi
  done < "$FORCED"
  rm -f "$FORCED"
}

# Lightweight in-foreground thermal + power + top-CPU profiler (~2s delta over /proc/*/stat)
sample_thermal_profile() {
  ts=$(date '+%H:%M:%S' 2>/dev/null || echo "00:00:00")
  # Battery power & chassis/battery temp
  cur=$(read_val /sys/class/power_supply/battery/current_now)
  vol=$(read_val /sys/class/power_supply/battery/voltage_now)
  btemp=$(read_val /sys/class/power_supply/battery/temp)
  pwr=$(awk -v c="${cur:-0}" -v v="${vol:-0}" 'BEGIN {
    if (c < 0) c = -c;
    # current_now may be uA (>10000) or mA; voltage_now is uV (>1000000) or mV
    ma = (c > 20000) ? c / 1000.0 : c;
    vv = (v > 100000) ? v / 1000000.0 : v / 1000.0;
    printf "%.1fW(%.0fmA)", ma * vv / 1000.0, ma;
  }')
  bt=$(awk -v t="${btemp:-0}" 'BEGIN {printf "%.1fC", t/10.0}')

  c8t=""
  g1t=""
  for z in /sys/class/thermal/thermal_zone*; do
    t=$(cat "$z/type" 2>/dev/null)
    case "$t" in
      cpu-8-1) c8t=$(cat "$z/temp" 2>/dev/null) ;;
      gpu-ss-1) g1t=$(cat "$z/temp" 2>/dev/null) ;;
    esac
  done
  f0=$(read_val /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq)
  f4=$(read_val /sys/devices/system/cpu/cpufreq/policy4/scaling_cur_freq)
  f8=$(read_val /sys/devices/system/cpu/cpufreq/policy8/scaling_cur_freq)

  # Capture 2-second CPU ticks delta across all processes
  s1="/data/local/tmp/.idroid-stat1"
  s2="/data/local/tmp/.idroid-stat2"
  awk '{
    # field 1 is pid, after ") " field 12=utime, 13=stime (14,15 overall)
    p = index($0, ") ");
    if (p > 0) {
      pid = substr($0, 1, index($0, " ") - 1);
      rest = substr($0, p + 2);
      n = split(rest, a, " ");
      if (n >= 13) print pid, a[12] + a[13];
    }
  }' /proc/[0-9]*/stat > "$s1" 2>/dev/null
  sleep 2
  awk '{
    p = index($0, ") ");
    if (p > 0) {
      pid = substr($0, 1, index($0, " ") - 1);
      rest = substr($0, p + 2);
      n = split(rest, a, " ");
      if (n >= 13) print pid, a[12] + a[13];
    }
  }' /proc/[0-9]*/stat > "$s2" 2>/dev/null

  # HZ=100 on Android arm64, 2 seconds => delta/2 = %CPU of one core
  top_pids=$(awk 'NR==FNR {t1[$1]=$2; next} ($1 in t1) {d=$2-t1[$1]; if (d>=4) printf "%d %s\n", d/2, $1}' "$s1" "$s2" 2>/dev/null | sort -rn | head -n 8)
  rm -f "$s1" "$s2"

  summary=""
  echo "$top_pids" | while IFS=' ' read -r pct pid; do
    [ -z "$pid" ] && continue
    comm=$(cat "/proc/$pid/comm" 2>/dev/null)
    cmd=$(tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null | awk '{print $1, $2}')
    # Shorten long paths to basename for readability
    short=$(echo "$cmd" | awk '{
      a=$1; sub(".*/", "", a);
      if ($2 != "" && $2 !~ /^-/) { b=$2; sub(".*/", "", b); printf "%s(%s)", a, b; }
      else printf "%s", a;
    }')
    case "$short" in
      libikernel.so*)
        if [ -n "$comm" ] && [ "$comm" != "libikernel.so" ]; then
          short="iOS:$comm"
        fi
        ;;
    esac
    [ -z "$short" ] && short="$comm"
    printf '%s%%:%s ' "$pct" "$short"
  done > /data/local/tmp/.idroid-top
  summary=$(cat /data/local/tmp/.idroid-top 2>/dev/null)
  rm -f /data/local/tmp/.idroid-top

  echo "[$ts] pwr=$pwr bat=$bt cpu8=$((${c8t:-0}/1000))C gpu=$((${g1t:-0}/1000))C freq=$((${f0:-0}/1000))/$((${f4:-0}/1000))/$((${f8:-0}/1000))MHz avail=$(kb_to_gb "$(mem_avail_kb)")GB adj=$(read_val "/proc/$IDROID_PID/oom_score_adj") | TOP: $summary" >> "$THERMALLOG"
  lines=$(wc -l < "$THERMALLOG" 2>/dev/null)
  if [ "${lines:-0}" -gt 120 ]; then
    tail -n 80 "$THERMALLOG" > "${THERMALLOG}.tmp" && mv -f "${THERMALLOG}.tmp" "$THERMALLOG"
  fi
}

BOOSTED=0
IDROID_PID=""
RECLAIMED_PID=""
TICKS=0
AWAY_TICKS=0
STOPPED=0  # whether this stay in iOS has stopped Android's apps

enter_boost() {
  LOW_SAMPLES=0
  STOPPED=0
  save_originals
  allow_realtime
  apply_xring_tuning
  start_floor
  start_hold
  BOOSTED=1
  reclaim_ram_once_for_pid
  is_idroid_foreground || { leave_boost; return; }
  protect_idroid_children
  no_gestures
  is_idroid_foreground || { leave_boost; return; }
  protect_memory
  TICKS=0
  AWAY_TICKS=0
  avail=$(kb_to_gb "$(mem_avail_kb)")
  echo "已激活 (可用内存 ${avail} GB, swappiness=$SWAPPINESS, 后台锁小核 0-3)" > "$STATEFILE"
  log "进入 iDroid 独享模式 (PID $IDROID_PID, 可用内存 ${avail} GB)"
}

leave_boost() {
  release_low
  stop_floor
  stop_hold
  give_gestures
  allow_forced_apps
  if [ "$BOOSTED" -eq 1 ]; then
    restore_originals
    BOOSTED=0
    echo "待机中 (已还原系统默认参数)" > "$STATEFILE"
    log "退出 iDroid 独享模式，已还原 swappiness=${ORIG_SWAPPINESS} 与 cpuset"
  fi
}

cleanup() {
  fast_ios
  leave_boost
  # With iOS open it stays on, as Android's default is; the next daemon can still undo it.
  find_idroid_pid || undo_lru
  [ "$(cat "$PIDFILE" 2>/dev/null)" = "$$" ] && rm -f "$PIDFILE"
  exit 0
}
trap cleanup TERM INT EXIT

settings put global settings_enable_monitor_phantom_procs false >/dev/null 2>&1
device_config put activity_manager max_phantom_processes 2147483647 >/dev/null 2>&1

echo "待机中 (等待打开 iDroid)" > "$STATEFILE"
allow_forced_apps  # what a daemon that was killed left
give_gestures
heal_floor
heal_hold
release_low
find_own
fast_ios  # what a daemon that was killed left slow
log "idroid-boostd v1.39 启动成功 (小米 18 Fold / 玄戒 O3, 初始可用内存 $(kb_to_gb "$(mem_avail_kb)") GB)"

while true; do
  find_idroid_pid || { [ "$BOOSTED" -eq 0 ] && choose_lru; }
  if [ -n "$IDROID_PID" ]; then
    [ "$GONE" -gt 0 ] && { log "iDroid 应用回来了（隔了约 $((GONE * 2)) 秒），iOS 没有重新开机"; GONE=0; SHORT=0; }
    own_group
  else
    mind_ios
  fi
  if [ -n "$IDROID_PID" ] && is_idroid_foreground; then
    AWAY_TICKS=0
    [ "$SLOW" = 1 ] && fast_ios
    if [ "$BOOSTED" -eq 0 ]; then
      enter_boost
    else
      TICKS=$((TICKS + 1))
      hold_reclaim
      protect_memory
      start_floor
      start_hold
      if [ "$STOPPED" -eq 0 ] && [ "$TICKS" -ge "$STOP_AFTER_TICKS" ]; then
        STOPPED=1
        release_low
        stop_android_apps
        protect_memory
      fi
      # New iOS processes start all the time: keep them from lmkd every ~16s, and record Watts,
      # temperatures and the busiest processes once a minute.
      if [ "$((TICKS % 30))" -eq 0 ]; then
        sample_thermal_profile
      fi
      if [ "$((TICKS % 4))" -eq 0 ]; then memory_priority; fi
      if [ "$((TICKS % 8))" -eq 0 ]; then
        apply_xring_tuning
        protect_idroid_children
        allow_realtime
        watch_gpu_host
        if [ -e "$KEEP_GESTURES" ]; then give_gestures; else no_gestures; fi
        avail=$(kb_to_gb "$(mem_avail_kb)")
        echo "已激活 (可用内存 ${avail} GB, swappiness=$SWAPPINESS, 后台锁小核 0-3)" > "$STATEFILE"
      fi
    fi
  else
    LOW_STALLED=0 LOW_MISSING=0 LOW_TIME= LOW_TOTAL=
    release_low
    LOW_SAMPLES=0
    AWAY_TICKS=$((AWAY_TICKS + 1))
    [ "$AWAY_TICKS" -ge "$SLOW_AFTER" ] && slow_ios
    if [ "$BOOSTED" -eq 1 ]; then
      if [ "$AWAY_TICKS" -ge "$LEAVE_DEBOUNCE" ]; then
        leave_boost
      fi
    elif [ $((AWAY_TICKS % 15)) -eq 0 ]; then
      give_gestures
    fi
    follow_front
  fi
  nap
done
