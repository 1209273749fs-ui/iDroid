#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later

# The reader of the Mali GPU's hardware counters (gpu/perf/counters), with Arm's libGPUCounters
# (MIT) at the commit below: build/counters/gpu-counters and LICENSES.txt.
#   CXX=... scripts/build-counters.sh [flags for the compiler and linker]
set -euo pipefail
cd "$(dirname "$0")/.."
PIN=438edc2d42aa1d96e81c4a91875aa7d109544a0e
SRC=${IDROID_COUNTERS_SRC:-work/src/libGPUCounters}
O=build/counters
if [ "$(git -C "$SRC" rev-parse HEAD 2>/dev/null || true)" != "$PIN" ]; then
  if [ -e "$SRC" ]; then
    echo "build-counters.sh: $SRC is not at $PIN: move it away" >&2
    exit 1
  fi
  mkdir -p "$SRC"
  git -C "$SRC" init -q
  for try in 1 2 3; do
    git -C "$SRC" fetch -q --depth 1 https://github.com/ARM-software/libGPUCounters "$PIN" && break
    [ "$try" = 3 ] && exit 1
    sleep $((try * 3))
  done
  git -C "$SRC" checkout -q FETCH_HEAD
fi
mkdir -p "$O"
# The library's own list: every source but the tests', each to an object, as many at once as there are CPUs.
OBJ=$(mktemp -d)
trap 'rm -rf "$OBJ"' EXIT
FLAGS=(-std=c++14 -O2 -fPIC -fno-exceptions -fno-rtti -DHWCPIPE_DEVICE_BUILDING=1
  -I "$SRC/hwcpipe/include" -I "$SRC/hwcpipe/src" -I "$SRC/backend/device/include" -I "$SRC/backend/device/src")
export CXX OBJ
{
  find "$SRC/hwcpipe/src" "$SRC/backend/device/src" -name '*.cpp'
  echo gpu/perf/counters/gpu-counters.cpp
} | xargs -P "$(getconf _NPROCESSORS_ONLN)" -I{} \
  sh -c 'f=$1; shift; "$CXX" "$@" -c "$f" -o "$OBJ/$(echo "$f" | tr / _).o"' sh {} "${FLAGS[@]}"
"$CXX" -o "$O/gpu-counters" "$OBJ"/*.o "$@"
{
  echo "libGPUCounters (https://github.com/ARM-software/libGPUCounters, $PIN)"
  echo
  cat "$SRC/LICENSE.md"
} > "$O/LICENSES.txt"
echo "built $O/gpu-counters"
