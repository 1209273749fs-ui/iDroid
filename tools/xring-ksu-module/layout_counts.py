# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only Duo SpringBoard comparison. Aggregate counts, anonymous order and cache metadata only."""
import json
import plistlib
import subprocess
import sys

BASE = "/data/data/dev.idroid.panel/files/duo/root/private/var/mobile/Library/SpringBoard/"


def layout(raw):
    doc = plistlib.loads(raw)
    result = {}

    def scan(items, folder=None):
        if not isinstance(items, list):
            raise ValueError("unexpected list")
        for item in items:
            if isinstance(item, list):
                scan(item, folder)
            elif isinstance(item, dict) and "iconLists" in item:
                scan(item["iconLists"], object())
            else:
                key = item.get("displayIdentifier") if isinstance(item, dict) else item
                if isinstance(key, str) and key:
                    result.setdefault(key, []).append(folder)

    scan(doc["iconLists"])
    scan(doc.get("buttonBar", []))
    return result


def compare(current, desired):
    shared = current.keys() & desired.keys()
    unique = [k for k in shared if len(current[k]) == len(desired[k]) == 1]
    return dict(current=len(current), desired=len(desired),
                missing=len(desired.keys() - current.keys()),
                missing_foldered=sum(None not in desired[k] for k in desired.keys() - current.keys()),
                extra=len(current.keys() - desired.keys()),
                ambiguous=len(shared) - len(unique),
                escaped=sum(current[k] == [None] and desired[k] != [None] for k in unique),
                foldered=sum(None not in v for v in current.values()))


def group_order(current, ids):
    """Return relative positions only when each target occurs once in one folder."""
    if not ids or len(set(ids)) != len(ids):
        raise ValueError("invalid targets")
    if any(len(current.get(k, [])) != 1 or current[k][0] is None for k in ids):
        return None
    if len({current[k][0] for k in ids}) != 1:
        return None
    return [ids.index(k) + 1 for k in current if k in ids]


def retained(current, ids, baseline):
    if sorted(baseline) != list(range(1, len(ids) + 1)):
        raise ValueError("invalid baseline")
    return group_order(current, ids) == baseline


def import_group_state(before, staged, source_recheck, ids):
    """Offline Tianmen preflight on three actual IconState byte snapshots.

    The caller must keep the source locked. A byte recheck can reject visible
    changes but is not a substitute for holding that lock through publication.
    """
    if len(ids) != 6 or any(not isinstance(k, str) or not k for k in ids):
        raise ValueError("expected six group members")
    if not all(isinstance(raw, bytes) and raw for raw in (before, staged, source_recheck)):
        raise ValueError("missing snapshot")
    if before != source_recheck:
        return "source-changed"
    order = group_order(layout(before), ids)
    if order is None:
        return "source-not-grouped"
    return retention_state(layout(staged), None, ids, order)


def retention_state(current, desired, ids, baseline):
    if retained(current, ids, baseline):
        return "retained"
    if any(len(current.get(k, [])) > 1 for k in ids):
        return "duplicate"
    if any(k not in current for k in ids):
        if desired is None:
            return "missing-no-plan"
        return "missing-planned" if retained(desired, ids, baseline) else "missing-plan-changed"
    if group_order(current, ids) is None:
        return "outside-or-split"
    return "reordered"


def sample(read, baseline=None):
    a, b = read("IconState"), read("DesiredIconState")
    if a != read("IconState") or b != read("DesiredIconState"):
        raise ValueError("layout changed during read")
    current = layout(a)
    ids = ["wiki.qaq." + x for x in ("fila", "xrash", "iGhostVT", "irisin", "Inspector")]
    ids.append("dev.idroid.ext.appleauth.importer")
    group = set(ids)
    # Each folder node has its own identity, even without a listIdentifier.
    order = group_order(current, ids)
    counts = dict(group_present=len(group & current.keys()),
                  group_foldered=sum(None not in current[k] for k in group & current.keys()))
    counts["group_together"] = order is not None
    counts["group_order"] = order
    desired = None if b == b"MISSING" else layout(b)
    if baseline is not None:
        counts["retention_state"] = retention_state(current, desired, ids, baseline)
        counts["retained"] = counts["retention_state"] == "retained"
        counts["desired_retained"] = None if desired is None else retained(desired, ids, baseline)
    if b == b"MISSING":
        return dict(**counts, current=len(current), desired=None,
                    foldered=sum(None not in v for v in current.values()))
    return dict(**counts, **compare(current, desired))


def cache_stats(shell):
    # Match fwprep/data.go clearLaunchServicesCaches. System-only stores
    # cannot stand in for the registry that includes third-party apps.
    command = """
cd /data/data/dev.idroid.panel/files/duo/root || exit 1
stat -c "prune %i %Y %s" System/Library/xpc/.launchd.pruned || exit 1
cd private/var || exit 1
for f in mobile/Library/Caches/*LaunchServices*.csstore \
 mobile/Containers/Data/InternalDaemon/*/Library/Caches/*LaunchServices*.csstore \
 containers/Data/InternalDaemon/*/Library/Caches/*LaunchServices*.csstore \
 containers/Data/System/*/Library/Caches/*LaunchServices*.csstore \
 containers/Shared/SystemGroup/*/Library/Caches/*LaunchServices*.csstore
do
    [ -f "$f" ] && [ ! -L "$f" ] || continue
    case "${f##*/}" in
        SystemDataOnly-com.apple.LaunchServices-*) kind=system ;;
        com.apple.LaunchServices-*) kind=regular ;;
        *) continue ;;
    esac
    stat -c "$kind %i %Y %s" "$f" || exit 1
done
echo done
"""
    lines = shell(command).decode("ascii").splitlines()
    if not lines or lines[-1] != "done":
        raise ValueError("incomplete cache inventory")
    stores = {"regular": [], "system": [], "prune": []}
    for line in lines[:-1]:
        kind, inode, modified, size = line.split()
        stores[kind].append([int(inode), int(modified), int(size)])
    if len(stores["prune"]) != 1:
        raise ValueError("missing prune stamp")
    return stores


if __name__ == "__main__":
    def fetch(name):
        path = BASE + name + ".plist"
        return subprocess.check_output(["adb", "-t", str(args.transport), "exec-out",
                                        f"su -mm -c 'if test -e {path}; then cat {path}; else printf MISSING; fi'"], timeout=8)
    try:
        import argparse
        parser = argparse.ArgumentParser()
        parser.add_argument("transport", type=int)
        parser.add_argument("--registry", action="store_true")
        parser.add_argument("--expect", help="six digits from the pre-upgrade group_order")
        args = parser.parse_args()
        result = sample(fetch, list(map(int, args.expect)) if args.expect is not None else None)
        if args.registry:
            result["registry"] = cache_stats(lambda cmd: subprocess.check_output(
                ["adb", "-t", str(args.transport), "exec-out", "su -mm -c '" + cmd + "'"],
                timeout=10))
        print(json.dumps(result))
        if result.get("retained") is False:
            sys.exit(2)
    except Exception:
        sys.exit("布局无法稳定读取，此次无效")
