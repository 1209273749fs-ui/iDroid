#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Run from an isolated directory with v226.sh copied as v236.sh.
set -e
cd "$(dirname "$0")"
. ./cc_guard.sh
k=/data/local/tmp/v2.3.6.keep
f=/data/data/dev.idroid.panel/files/duo
mkdir /data/local/tmp/cc235.lock || exit 1
armed=0
finish() {
  rc=$?
  trap - EXIT HUP INT TERM
  if [ "$armed" = 1 ] && [ -e "$k/args.ok" ]; then
    sh v236.sh end >/dev/null || rc=2
    if [ -e "$k/args.ok" ]; then rc=2; else echo restored; fi
  fi
  rmdir /data/local/tmp/cc235.lock
  exit "$rc"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM
case "${1:-}" in ""|*[!0-9a-f]*) exit 1;; esac
[ "${#1}" = 64 ] || exit 1
ready=$(sh v236.sh ready) || { echo preflight-failed; exit 1; }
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
armed=1
sh v236.sh open 4层转 copy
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
sh v236.sh see "$group" ccauto
test -s "/data/local/tmp/$(cat "$k/run")/$group.copy" || { echo empty-window; exit 1; }
