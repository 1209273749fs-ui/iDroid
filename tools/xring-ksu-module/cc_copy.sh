#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Run from an isolated directory with v226.sh copied as v2314.sh.
set -e
cd "$(dirname "$0")"
. ./cc_guard.sh
k=/data/local/tmp/v2.3.14.keep
f=/data/data/dev.idroid.panel/files/duo
mkdir /data/local/tmp/cc235.lock || exit 1
armed=0
paused=0
marker=$f/cc-maker-pause
finish() {
  rc=$?
  trap - EXIT HUP INT TERM
  if [ "$paused" = 1 ]; then rmdir "$marker" || rc=2; fi
  if [ "$armed" = 1 ] && [ -e "$k/args.ok" ]; then
    sh v2314.sh end >/dev/null || rc=2
    if [ -e "$k/args.ok" ]; then rc=2; else echo restored; fi
  fi
  rmdir /data/local/tmp/cc235.lock
  exit "$rc"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM
case "${1:-}" in ""|*[!0-9a-f]*) exit 1;; esac
[ "${#1}" = 64 ] || exit 1
ready=$(sh v2314.sh ready) || { echo preflight-failed; exit 1; }
test -s "$k/run" && grep -qxE "^v2[.]3[.]14-[0-9]{4}-[0-9]{6}$" "$k/run" || exit 1
case "$ready" in *"SHA-256 $1"*) ;; *) echo wrong-apk; exit 1;; esac
# cur= on the inactive display can also match. Match the default display only.
size=$(dumpsys window displays | awk '/mDisplayId=[0-9]+ / {active=($0 ~ /mDisplayId=0 /)}
  active && match($0, /cur=[0-9]+x[0-9]+/) {print substr($0,RSTART+4,RLENGTH-4); exit}')
case "$size" in
  1168x1712) group=cc;;
  2364x1672) group=innercc;;
  *) echo wrong-display; exit 1;;
esac
cc_sample
sleep 1
cc_sample
if [ "${3:-}" = grid ]; then
  [ "$group" = innercc ] || exit 1
  export CC_GRID_CHECK=1
fi
unset CC_DRAG_MS
case "${2:-}" in
  drag300|drag600)
    [ "$group" = innercc ] && [ "${3:-}" = grid ] || exit 1
    export CC_DRAG_MS=${2#drag}
    set -- "$1" events grid;;
esac
armed=1
case ${2:-copy} in
  bounded|pace|exact|events|split|reserve|pause|small) sh v2314.sh open 默认 "$2"
         # Use identical extra settling time for both allocation trials.
         # Keep the original grid check and refresh log offsets only after it settles.
         case "$2" in
           events|split|reserve|pause|small)
             i=0
             while [ "$i" -lt 30 ]; do
               cc_sample || exit 1
               sleep 1
               i=$((i+1))
             done
             cc_sample || exit 1
             if [ "$2" = pause ] || [ "$2" = small ]; then
               mkdir "$marker" || exit 1
               paused=1
             fi;;
         esac
         sh v2314.sh see "$group" ccauto short
         if [ "$paused" = 1 ]; then
           expected=paused
           if [ "$2" = small ]; then expected=small; fi
           grep -aqx "m2v-maker $expected" "$f/gpu-host.log" || { echo pause-unconfirmed; exit 1; }
         fi
         exit 0;;
  short) sh v2314.sh open 默认
         sh v2314.sh see "$group" ccauto short
         exit 0;;
  default) sh v2314.sh open 默认
           sh v2314.sh see "$group" ccauto
           exit 0;;
  layers) [ "$group" = innercc ] && [ "${CC_GRID_CHECK:-}" = 1 ] || exit 1
          sh v2314.sh open 4层转 copy;;
  copy) sh v2314.sh open 4层转 copy;;
  *) exit 1;;
esac
for i in 1 2 3; do
  cc_sample
  sleep 1
done
samples=$(grep -ac 'copy_us n=[0-9]' "$f/gpu-host.log" || :)
[ "${samples:-0}" -ge 2 ] || { echo insufficient-copy-samples; exit 1; }
if grep -aqE 'planes: (GL retry|GL reset|output allocation failed|delivery stalled)' "$f/ikernel.log" "$f/gpu-host.log"; then
  echo startup-plane-error
  exit 1
fi
if [ "${2:-}" = layers ]; then
  sh v2314.sh see "$group" ccauto short
else
  sh v2314.sh see "$group" ccauto
fi
test -s "/data/local/tmp/$(cat "$k/run")/$group.copy" || { echo empty-window; exit 1; }
