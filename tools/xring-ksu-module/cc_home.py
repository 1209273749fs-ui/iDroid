# SPDX-License-Identifier: GPL-3.0-or-later
"""Run one guarded inner-screen trial against a locally vetted coarse home grid."""
import argparse
import io
import re
import subprocess
from PIL import Image, ImageChops, ImageStat


def coarse(image):
    return image.convert("RGB").resize((40, 28), Image.Resampling.BOX)


def matches(ref, frame):
    if frame.size != (2364, 1672):
        return False
    diff = ImageChops.difference(ref, coarse(frame))
    # Reject uniform references and local changes hidden by a global average.
    return (min(ImageStat.Stat(ref).stddev) > 25
            and max(ImageStat.Stat(diff).mean) < 6
            and sum(max(diff.getpixel((x, y))) > 40
                    for y in range(diff.height) for x in range(diff.width)) <= 10)


def check(adb, ref):
    data = subprocess.check_output(adb + ["exec-out", "screencap", "-p"], timeout=8)
    with Image.open(io.BytesIO(data[data.index(b"\x89PNG"):])) as frame:
        return matches(ref, frame)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("transport", type=int)
    parser.add_argument("digest")
    parser.add_argument("reference")
    parser.add_argument("mode", choices=["short", "bounded", "pace", "exact", "events", "reserve", "split", "layers"])
    args = parser.parse_args()
    if not re.fullmatch("[0-9a-f]{64}", args.digest):
        parser.error("invalid digest")
    adb = ["adb", "-t", str(args.transport)]
    with Image.open(args.reference) as image:
        ref = coarse(image)
    if not check(adb, ref):
        raise SystemExit("initial home mismatch")
    cmd = f"sh /data/local/tmp/cctrace2312/cc_copy.sh {args.digest} {args.mode} grid"
    with subprocess.Popen(adb + ["shell", "-T", f"su -mm -c '{cmd}'"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          text=True, encoding="utf-8", errors="replace") as proc:
        accepted = False
        for line in proc.stdout:
            if line.strip() == "check-home-grid":
                try:
                    accepted = check(adb, ref)
                except (ValueError, OSError, subprocess.SubprocessError):
                    accepted = False
                proc.stdin.write("match\n" if accepted else "stop\n")
                proc.stdin.flush()
            else:
                print(line.strip(), flush=True)
        raise SystemExit(proc.wait() or int(not accepted))


if __name__ == "__main__":
    main()
