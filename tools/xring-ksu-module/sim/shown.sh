#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
dir=$(mktemp -d)
trap 'rm -f "$dir/functions" "$dir/log"; rmdir "$dir"' EXIT
sed -n '/^shown_key() {/,/^start() {/p' "${1:-$(dirname "$0")/../v226.sh}" | sed '$d' > "$dir/functions"
. "$dir/functions"
log=$dir/log
printf 't1\tapp 42\tshown\tx\nt2\tapp 42\tother\tshown\n' > "$log"
old=$(shown_key "$log")
[ "$old" = 't1 app 42' ]
if new_shown "$log" "$old" 42; then exit 1; fi
printf 't3\tapp 74\tshown\tx\n' > "$log"
new_shown "$log" "$old" 74
for pid in 42 "" "74 42"; do
  if new_shown "$log" "$old" "$pid"; then exit 1; fi
done
printf 't4\tapp 42\tshown\tx\n' >> "$log"
new_shown "$log" "$old" 42
echo shown-pass
