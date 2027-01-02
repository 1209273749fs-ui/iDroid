#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only Tianmen session evidence. Never launch an activity or read a screenshot."""
import argparse
import json
import re
import subprocess

HOST = "dev.idroid.panel"
CLIENT = "dev.tianmen.duo.lab"


def status(activities, services, windows, layers):
    focused = [line for line in windows.splitlines() if "mCurrentFocus=" in line]
    owner = any(CLIENT + "/" in line and ".Desk" in line for line in focused)
    resumed = [line for line in activities.splitlines()
               if re.search(r"(?:topResumedActivity|mResumedActivity|ResumedActivity)\s*[:=]", line)]
    client = any(CLIENT + "/" in line and ".Desk" in line for line in resumed)
    bridge = HOST + "/.TianmenBridge" in services
    bound = CLIENT in services and bridge
    parents = {}
    names = {}
    for line in layers.splitlines():
        m = re.search(r'RequestedLayerState\{(.*?)#(\d+) parentId=(\d+)', line)
        if m:
            names[m[2]] = m[1]
            parents[m[2]] = m[3]
    embedded = False
    for node, name in names.items():
        if name != "iDroid panel":
            continue
        hosted = False
        for _ in range(24):
            node = parents.get(node)
            if node is None:
                break
            label = names.get(node,'')
            hosted |= "SurfaceControlViewHost[dev.idroid.panel]" in label
            if hosted and CLIENT + "/" in label and ".Desk" in label:
                embedded = True
                break
    return dict(client_focused=owner, client_resumed=client, bridge_registered=bridge,
                client_bound=bound, embedded=embedded, session_seen=client and owner and bound and embedded)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("transport", type=int)
    args = parser.parse_args()

    def shell(command):
        return subprocess.check_output(["adb","-t",str(args.transport),"shell",command],
                                       timeout=12).decode("utf8","replace").strip()

    if shell("getprop ro.product.device") != "lhasa":
        raise SystemExit("unexpected device")
    result = status(shell("dumpsys -t 4 activity activities | grep -F -e dev.idroid.panel/ -e dev.tianmen.duo.lab/ || :"),
                    shell("dumpsys -t 4 activity services dev.idroid.panel | grep -E 'TianmenBridge|dev.tianmen.duo.lab' || :"),
                    shell("dumpsys -t 4 window | grep mCurrentFocus || :"),
                    shell("dumpsys SurfaceFlinger --list"))
    print(json.dumps(result, sort_keys=True))
    # This only identifies the Android session. Confirm iOS and touch separately.
    return 0 if result["session_seen"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
