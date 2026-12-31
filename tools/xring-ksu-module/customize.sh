#!/system/bin/sh
# iDroid XRING O3 Boost - KernelSU installer (supports both permanent & temporary root)

ui_print "============================================="
ui_print "  iDroid 玄戒 O3 独享模式 (小米 18 Fold) v1.26"
ui_print "============================================="

# KernelSU makes the module live with no reboot, which would end a temporary root
# (userspace/ksud/src/hot_install.rs); one that does not know these leaves it for the next boot.
MODULE_HOT_INSTALL_REQUEST=true
MODULE_HOT_RUN_SCRIPT=service.sh

set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/service.sh" 0 0 0755
set_perm "$MODPATH/action.sh" 0 0 0755
set_perm "$MODPATH/uninstall.sh" 0 0 0755
set_perm "$MODPATH/bin/idroid-boostd.sh" 0 0 0755

# Create default user whitelist if not already present (preserved across upgrades)
WHITELIST="/data/adb/idroid-boost-whitelist.txt"
if [ ! -f "$WHITELIST" ]; then
  cat <<'EOF' > "$WHITELIST"
# 每行一个包名前缀（支持精确包名或前缀匹配），切入 iDroid 时绝不清理以下应用
dev.idroid.panel
com.termux
me.weishu.kernelsu
com.rifsxd.ksunext
com.tencent.mm
com.tencent.mobileqq
com.miui.
com.xiaomi.
com.android.
com.google.android.gms
com.google.android.inputmethod
com.sohu.inputmethod
com.baidu.input
com.iflytek.inputmethod
org.fcitx.
EOF
  chmod 0644 "$WHITELIST"
  ui_print "- 已生成默认白名单: $WHITELIST"
fi

# Keep a runtime copy in /data/adb/idroid-xring-boost so temporary-root users
# can run immediately WITHOUT rebooting (before KernelSU promotes modules_update).
LIVE_DIR="/data/adb/idroid-xring-boost"
mkdir -p "$LIVE_DIR"
cp -f "$MODPATH/bin/idroid-boostd.sh" "$LIVE_DIR/idroid-boostd.sh"
chmod 0755 "$LIVE_DIR/idroid-boostd.sh"

# Stop any previous instance cleanly, then start immediately for temp-root users
PIDFILE="/data/local/tmp/idroid-boostd.pid"
if [ -f "$PIDFILE" ]; then
  OLD_PID=$(cat "$PIDFILE" 2>/dev/null)
  if [ -n "$OLD_PID" ] && [ -d "/proc/$OLD_PID" ]; then
    # It restores the settings and removes its PID file as it ends, once its present step is over:
    # started before that, the new one would lose its file and take the tuned values for Android's.
    kill "$OLD_PID" 2>/dev/null
    n=0
    while [ -d "/proc/$OLD_PID" ] && [ "$n" -lt 20 ]; do
      sleep 1
      n=$((n + 1))
    done
  fi
  rm -f "$PIDFILE"
fi

if command -v setsid >/dev/null 2>&1; then
  setsid /system/bin/sh "$LIVE_DIR/idroid-boostd.sh" </dev/null >/dev/null 2>&1 &
else
  nohup /system/bin/sh "$LIVE_DIR/idroid-boostd.sh" </dev/null >/dev/null 2>&1 &
fi
sleep 1

if [ -f "$PIDFILE" ] && [ -d "/proc/$(cat "$PIDFILE" 2>/dev/null)" ]; then
  ui_print "- 守护进程已免重启立即启动 (PID $(cat "$PIDFILE"))！"
  ui_print "- 临时 Root 用户无需重启，现在直接打开 iDroid 即可生效。"
else
  ui_print "- 安装完成；如未自动启动，请在 KernelSU 模块页点击【操作】按钮启动。"
fi
ui_print "============================================="
