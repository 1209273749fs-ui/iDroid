#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Passive recorder: one row every 10 s, no touch, no screenshot. Ends with the file `stop` or after $1 s.
O=/data/local/tmp/tm-game; B=/sys/class/power_supply/battery; C=/sys/fs/cgroup/apps/uid_10322; F=/data/data/dev.tianmen.duo.lab/files/duo
mkdir -p $O; rm -f $O/stop; echo $$ > $O/pid; : > $O/lat.txt
z() { for d in /sys/class/thermal/thermal_zone*; do [ "$(cat $d/type)" = "$1" ] && { echo $d/temp; return; }; done; }
ZS=$(z shell-thermal); ZD=$(z display_therm); ZQ=$(z quiet_therm); ZG=$(z gpu-ss-max); ZC=$(z cpu-ss-max)
CD=""; for d in /sys/class/thermal/cooling_device*; do case $(cat $d/type) in cpufreq-*|devfreq-gpu*|gpu-hotplug) CD="$CD $d/cur_state";; esac; done
wc -c $F/gpu-host.log $F/ikernel.log > $O/logs.start; ls -la $F/root/private/var/idroid/home-ready >> $O/logs.start
echo "time,plug,level,uA,uV,batt,shell,display,quiet,gpuT,cpuT,gpuHz,cpu0,cpu4,cpu8,cool,availKB,swapFreeKB,cg,cgswap,ui,uifd,host,hostfd,ios,fgd" > $O/rows.csv
T0=$(cut -d. -f1 /proc/uptime); n=0
while [ ! -e $O/stop ]; do
  T=$(cut -d. -f1 /proc/uptime); [ $((T-T0)) -gt $1 ] && break
  U=$(pidof dev.tianmen.duo.lab | cut -d' ' -f1); H=$(pidof libgpuhost.so | cut -d' ' -f1)
  if [ $((n%3)) = 0 ]; then FG=$(dumpsys window 2>/dev/null | grep -c 'mCurrentFocus=.*tianmen'); L=$(dumpsys SurfaceFlinger --list | grep -oE 'iDroid panel#[0-9]+' | head -1); K=$(ps -A -o NAME | grep -c libikernel); fi
  PL=$(cat /sys/class/power_supply/*/online 2>/dev/null | tr '\n' ' ')
  echo "$(date +%T),$PL,$(cat $B/capacity),$(cat $B/current_now),$(cat $B/voltage_now),$(cat $B/temp),$(cat $ZS),$(cat $ZD),$(cat $ZQ),$(cat $ZG),$(cat $ZC),$(cat /sys/class/devfreq/gpufreq_core/cur_freq),$(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq),$(cat /sys/devices/system/cpu/cpufreq/policy4/scaling_cur_freq),$(cat /sys/devices/system/cpu/cpufreq/policy8/scaling_cur_freq),$(cat $CD | tr '\n' ' '),$(grep MemAvailable /proc/meminfo | tr -dc 0-9),$(grep SwapFree /proc/meminfo | tr -dc 0-9),$(cat $C/memory.current),$(cat $C/memory.swap.current),$U,$(ls /proc/$U/fd 2>/dev/null | wc -l),$H,$(ls /proc/$H/fd 2>/dev/null | wc -l),$K,$FG" >> $O/rows.csv
  echo "# $(date +%T)" >> $O/lat.txt; dumpsys SurfaceFlinger --latency "$L" >> $O/lat.txt 2>/dev/null
  n=$((n+1)); E=$(cut -d. -f1 /proc/uptime); S=$((T+10-E)); [ $S -gt 0 ] && sleep $S
done
wc -c $F/gpu-host.log $F/ikernel.log > $O/logs.end; ls -la $F/root/private/var/idroid/home-ready >> $O/logs.end; echo "ended $(date +%T)" >> $O/logs.end; rm -f $O/pid