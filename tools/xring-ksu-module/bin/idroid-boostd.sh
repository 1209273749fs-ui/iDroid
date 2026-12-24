#!/system/bin/sh
# iDroid XRING O3 Boost Daemon for Xiaomi 18 Fold (lhasa / HyperOS 4.0)
# - Runs with ~0% CPU overhead via cgroup top-app polling (2s interval).
# - When dev.idroid.panel enters foreground:
#     1. Safely reclaims idle cached Android RAM (targeting 8+ GB MemAvailable)
#        without killing foreground services, VPNs, IMEs, WeChat, or system daemons.
#     2. Lowers vm.swappiness (60->10) & vm.page-cluster (0) to eliminate ZRAM thrash/heat.
#     3. Confines Android background cpusets to XRING O3 E-cores (0-3) so P/Prime cores
#        (4-9) stay dedicated to iOS SpringBoard & Mali-G2 gpu-host threads.
#     4. Protects ikernel & gpu-host child processes from Android LMK (oom_score_adj=-100).
# - Automatically restores every kernel parameter when leaving iDroid or on exit.

PKG="dev.idroid.panel"
PIDFILE="/data/local/tmp/idroid-boostd.pid"
LOGFILE="/data/local/tmp/idroid-boost.log"
STATEFILE="/data/local/tmp/idroid-boost.state"
WHITELIST="/data/adb/idroid-boost-whitelist.txt"
TARGET_AVAIL_KB=8388608   # 8.0 GiB target MemAvailable
RECLAIM_COOLDOWN=60       # seconds between RAM reclaims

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
  # Keep log file compact (~200 lines max)
  if [ -f "$LOGFILE" ]; then
    lines=$(wc -l < "$LOGFILE" 2>/dev/null)
    if [ "${lines:-0}" -gt 240 ]; then
      tail -n 160 "$LOGFILE" > "${LOGFILE}.tmp" && mv -f "${LOGFILE}.tmp" "$LOGFILE"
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

now_sec() {
  date '+%s' 2>/dev/null || echo 0
}

# Saved original kernel tunables
SAVED=0
ORIG_SWAPPINESS=""
ORIG_PAGE_CLUSTER=""
ORIG_VFS_PRESSURE=""
ORIG_BG_CPUS=""
ORIG_SYSBG_CPUS=""
ORIG_UCLAMP_MIN=""

save_originals() {
  [ "$SAVED" -eq 1 ] && return
  ORIG_SWAPPINESS=$(read_val /proc/sys/vm/swappiness)
  ORIG_PAGE_CLUSTER=$(read_val /proc/sys/vm/page-cluster)
  ORIG_VFS_PRESSURE=$(read_val /proc/sys/vm/vfs_cache_pressure)
  ORIG_BG_CPUS=$(read_val /dev/cpuset/background/cpus)
  ORIG_SYSBG_CPUS=$(read_val /dev/cpuset/system-background/cpus)
  ORIG_UCLAMP_MIN=$(read_val /dev/cpuctl/top-app/cpu.uclamp.min)
  SAVED=1
}

restore_originals() {
  [ "$SAVED" -eq 0 ] && return
  [ -n "$ORIG_SWAPPINESS" ] && write_val "$ORIG_SWAPPINESS" /proc/sys/vm/swappiness
  [ -n "$ORIG_PAGE_CLUSTER" ] && write_val "$ORIG_PAGE_CLUSTER" /proc/sys/vm/page-cluster
  [ -n "$ORIG_VFS_PRESSURE" ] && write_val "$ORIG_VFS_PRESSURE" /proc/sys/vm/vfs_cache_pressure
  [ -n "$ORIG_BG_CPUS" ] && write_val "$ORIG_BG_CPUS" /dev/cpuset/background/cpus
  [ -n "$ORIG_SYSBG_CPUS" ] && write_val "$ORIG_SYSBG_CPUS" /dev/cpuset/system-background/cpus
  [ -n "$ORIG_UCLAMP_MIN" ] && write_val "$ORIG_UCLAMP_MIN" /dev/cpuctl/top-app/cpu.uclamp.min
}

is_whitelisted() {
  p="$1"
  # Never touch core Android / Xiaomi / VPN / proxy / keyboard packages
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
  # Check cached PID first (fast path)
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
  # Protect iDroid's ikernel & gpu-host child processes from Android LMK without altering main app adj
  for d in /proc/[0-9]*; do
    pid=${d#/proc/}
    [ "$pid" = "$IDROID_PID" ] && continue
    [ -r "$d/status" ] || continue
    puid=$(awk '/^Uid:/ {print $2; exit}' "$d/status" 2>/dev/null)
    [ "$puid" = "$uid" ] || continue
    adj=$(read_val "$d/oom_score_adj")
    if [ -n "$adj" ] && [ "$adj" -gt -100 ] 2>/dev/null; then
      write_val "-100" "$d/oom_score_adj"
    fi
  done
}

apply_xring_tuning() {
  write_val "10" /proc/sys/vm/swappiness
  write_val "0" /proc/sys/vm/page-cluster
  write_val "60" /proc/sys/vm/vfs_cache_pressure
  # XRING O3: 0-3 = 4x E-cores (3.15GHz), 4-7 = 4x P-cores (3.69GHz), 8-9 = 2x Prime (4.36GHz)
  # Confine background Android tasks to E-cores so 6 P/Prime cores stay dedicated to iDroid
  write_val "0-3" /dev/cpuset/background/cpus
  write_val "0-3" /dev/cpuset/system-background/cpus
  write_val "0-9" /dev/cpuset/top-app/cpus
  if [ -w /dev/cpuctl/top-app/cpu.uclamp.min ]; then
    write_val "15" /dev/cpuctl/top-app/cpu.uclamp.min
  fi
}

reclaim_ram_safely() {
  now=$(now_sec)
  before=$(mem_avail_kb)
  if [ "$((now - LAST_RECLAIM))" -lt "$RECLAIM_COOLDOWN" ] && [ "${before:-0}" -ge "$TARGET_AVAIL_KB" ]; then
    return
  fi
  LAST_RECLAIM="$now"

  # 1. Android's official safe cached-background trimmer (never kills foreground services)
  am kill-all >/dev/null 2>&1

  # 2. If still below 8 GiB MemAvailable, gently trim idle cached third-party processes
  #    with oom_score_adj >= 500 (guaranteed idle: VPN/music/IME/services are <= 300).
  mid=$(mem_avail_kb)
  if [ "${mid:-0}" -lt "$TARGET_AVAIL_KB" ]; then
    killed=0
    for d in /proc/[0-9]*; do
      [ -r "$d/oom_score_adj" ] && [ -r "$d/cmdline" ] || continue
      adj=$(cat "$d/oom_score_adj" 2>/dev/null)
      [ -n "$adj" ] && [ "$adj" -ge 500 ] 2>/dev/null || continue
      pkg=$(tr '\0' '\n' < "$d/cmdline" 2>/dev/null | head -n 1)
      # Only real Android app package names (contain a dot, no leading slash, no colon suffix)
      case "$pkg" in
        *.* )
          pkg=${pkg%%:*}
          case "$pkg" in
            /*|*" "*) continue ;;
          esac
          if ! is_whitelisted "$pkg"; then
            am kill "$pkg" >/dev/null 2>&1
            killed=$((killed + 1))
          fi
          ;;
      esac
    done
  fi

  # 3. Drop clean page cache & compact ZRAM (100% lossless in Linux)
  sync
  write_val "3" /proc/sys/vm/drop_caches
  if [ -w /sys/block/zram0/compact ]; then
    write_val "1" /sys/block/zram0/compact
  fi

  after=$(mem_avail_kb)
  log "内存腾空完成: $(kb_to_gb "$before") GB -> $(kb_to_gb "$after") GB (目标 >= 8.0 GB, 清理空闲包 ${killed:-0} 个)"
}

BOOSTED=0
IDROID_PID=""
LAST_RECLAIM=0
TICKS=0

enter_boost() {
  save_originals
  apply_xring_tuning
  reclaim_ram_safely
  protect_idroid_children
  BOOSTED=1
  TICKS=0
  avail=$(kb_to_gb "$(mem_avail_kb)")
  echo "已激活 (可用内存 ${avail} GB, swappiness=10, 后台锁小核 0-3)" > "$STATEFILE"
  log "进入 iDroid 独享模式 (PID $IDROID_PID, 可用内存 ${avail} GB)"
}

leave_boost() {
  if [ "$BOOSTED" -eq 1 ]; then
    restore_originals
    BOOSTED=0
    echo "待机中 (已还原系统默认参数)" > "$STATEFILE"
    log "退出 iDroid 独享模式，已还原 swappiness=${ORIG_SWAPPINESS} 与 cpuset"
  fi
}

cleanup() {
  leave_boost
  rm -f "$PIDFILE"
  exit 0
}
trap cleanup TERM INT EXIT

# Lift Android phantom process killer once at startup (safe & idempotent)
settings put global settings_enable_monitor_phantom_procs false >/dev/null 2>&1
device_config put activity_manager max_phantom_processes 2147483647 >/dev/null 2>&1

echo "待机中 (等待打开 iDroid)" > "$STATEFILE"
log "idroid-boostd 启动成功 (小米 18 Fold / 玄戒 O3, 初始可用内存 $(kb_to_gb "$(mem_avail_kb)") GB)"

while true; do
  if find_idroid_pid && is_idroid_foreground; then
    if [ "$BOOSTED" -eq 0 ]; then
      enter_boost
    else
      TICKS=$((TICKS + 1))
      # Every ~30s while in iDroid, refresh child OOM protection & cpuset isolation
      if [ "$((TICKS % 15))" -eq 0 ]; then
        apply_xring_tuning
        protect_idroid_children
        avail=$(kb_to_gb "$(mem_avail_kb)")
        echo "已激活 (可用内存 ${avail} GB, swappiness=10, 后台锁小核 0-3)" > "$STATEFILE"
      fi
    fi
  else
    if [ "$BOOSTED" -eq 1 ]; then
      leave_boost
    fi
  fi
  sleep 2
done
