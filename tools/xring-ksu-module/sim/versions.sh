#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# No root, app, or real backup paths. Exercise production dispatch and exclusion.
set -eu
src=${1:-$(dirname "$0")/../v226.sh}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/versions.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
{
    sed -n '/^REV=/,/^recent_slabs()/p' "$src"
    echo 'T=$1; K=$T/$REV.keep'
    sed -n '/^stop() /,/^done$/p' "$src"
    echo 'echo "$REV"'
} > "$tmp/body"
for pair in 226:2.2.6 234:2.3.4 2313:2.3.13 2314:2.3.14 2315:2.3.15 240:2.4.0; do
    script=$tmp/v${pair%:*}.sh
    rev=v${pair#*:}
    cp "$tmp/body" "$script"
    [ "$(sh "$script" "$tmp")" = "$rev" ]
    for other in v2.2.6 v2.3.0 v2.3.1 v2.3.4 v2.3.13 v2.3.14 v2.3.15 v2.4.0 v9.9.9; do
        mkdir -p "$tmp/$other.keep"
        echo saved > "$tmp/$other.keep/args.ok"
        if sh "$script" "$tmp" >/dev/null; then
            [ "$other" = "$rev" ]
        else
            [ "$other" != "$rev" ]
        fi
        [ "$(cat "$tmp/$other.keep/args.ok")" = saved ]
        rm "$tmp/$other.keep/args.ok"
    done
done
echo 'version dispatch and backup exclusion: 54 cases passed'
