# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only Duo SpringBoard comparison. Only counts and anonymous group order leave memory."""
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


def sample(read):
    a, b = read("IconState"), read("DesiredIconState")
    if a != read("IconState") or b != read("DesiredIconState"):
        raise ValueError("layout changed during read")
    current = layout(a)
    ids = ["wiki.qaq." + x for x in ("fila", "xrash", "iGhostVT", "irisin", "Inspector")]
    ids.append("dev.idroid.ext.appleauth.importer")
    group = set(ids)
    # Each folder node has its own identity, even without a listIdentifier.
    together = (all(len(current.get(k, [])) == 1 and current[k][0] is not None for k in ids)
                and len({current[k][0] for k in ids}) == 1)
    counts = dict(group_present=len(group & current.keys()),
                  group_foldered=sum(None not in current[k] for k in group & current.keys()))
    counts["group_together"] = together
    counts["group_order"] = [ids.index(k) + 1 for k in current if k in group] if together else None
    if b == b"MISSING":
        return dict(**counts, current=len(current), desired=None,
                    foldered=sum(None not in v for v in current.values()))
    return dict(**counts, **compare(current, layout(b)))


if __name__ == "__main__":
    def fetch(name):
        path = BASE + name + ".plist"
        return subprocess.check_output(["adb", "-t", str(int(sys.argv[1])), "exec-out",
                                        f"su -mm -c 'if test -e {path}; then cat {path}; else printf MISSING; fi'"], timeout=8)
    try:
        print(json.dumps(sample(fetch)))
    except Exception:
        sys.exit("布局无法稳定读取，此次无效")
