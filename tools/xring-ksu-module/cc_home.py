# SPDX-License-Identifier: GPL-3.0-or-later
"""Run one guarded inner-screen trial against a locally vetted coarse home grid."""
import argparse
import io
import re
import subprocess
from PIL import Image, ImageChops, ImageStat


def coarse(image):
    return image.convert("RGB").resize((40, 28), Image.Resampling.BOX)


def matches(ref, frame, *, diagnose=False):
    if frame.size != (2364, 1672):
        if diagnose:
            print("grid: wrong geometry", flush=True)
        return False
    diff = ImageChops.difference(ref, coarse(frame))
    # Reject uniform references and local changes hidden by a global average.
    spread = min(ImageStat.Stat(ref).stddev)
    mean = max(ImageStat.Stat(diff).mean)
    changed = sum(max(diff.getpixel((x, y))) > 40
                  for y in range(diff.height) for x in range(diff.width))
    if diagnose:
        print(f"grid: spread={spread:.2f} mean={mean:.2f} changed={changed}", flush=True)
    return spread > 25 and mean < 6 and changed <= 10


def check(adb, ref):
    data = subprocess.check_output(adb + ["exec-out", "screencap", "-p"], timeout=8)
    with Image.open(io.BytesIO(data[data.index(b"\x89PNG"):])) as frame:
        return matches(ref, frame, diagnose=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("transport", type=int)
    parser.add_argument("digest")
    parser.add_argument("reference")
    parser.add_argument("mode", choices=["short", "bounded", "pace", "exact", "events", "small", "pause", "reserve", "split", "layers", "drag300", "drag600"])
    parser.add_argument("--sched", help="exclusive local numeric trace file, unprivileged probe")
    parser.add_argument("--io-digest", help="opt in to root read_bytes with pinned probe SHA256")
    parser.add_argument("--initial-reference", help="separately vetted coarse grid before restart")
    args = parser.parse_args()
    if args.io_digest is not None and (not args.sched or not re.fullmatch("[0-9a-f]{64}", args.io_digest)):
        parser.error("need --sched and valid probe digest")
    if not re.fullmatch("[0-9a-f]{64}", args.digest):
        parser.error("invalid digest")
    adb = ["adb", "-t", str(args.transport)]
    with Image.open(args.reference) as image:
        ref = coarse(image)
    initial = ref
    if args.initial_reference:
        with Image.open(args.initial_reference) as image:
            initial = coarse(image)
    if not check(adb, initial):
        raise SystemExit("initial home mismatch")
    cmd = f"sh /data/local/tmp/cctrace2314/cc_copy.sh {args.digest} {args.mode} grid"
    probe = None
    with subprocess.Popen(adb + ["shell", "-T", f"su -mm -c '{cmd}'"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          text=True, encoding="utf-8", errors="replace") as proc:
        accepted = False
        for line in proc.stdout:
            if line.strip() == "check-home-grid":
                try:
                    accepted = check(adb, ref)
                except (ValueError, OSError, subprocess.SubprocessError):
                    print("grid: capture failed", flush=True)
                    accepted = False
                if accepted and args.sched:
                    try:
                        with open(args.sched, "xb") as trace:
                            path = "/data/local/tmp/cctrace2314/cc_sched"
                            command = path + " $(pgrep -x SpringBoard) $(pgrep -x backboardd)"
                            if args.io_digest:
                                command = (f"su -mm -c 'exec 7<{path} || exit 10; "
                                           f"test $(sha256sum /proc/$$/fd/7 | cut -c1-64) = {args.io_digest} "
                                           "&& /proc/$$/fd/7 $(pgrep -x SpringBoard) $(pgrep -x backboardd) --io'")
                            probe = subprocess.Popen(adb + ["shell", "-T", command],
                                stdout=trace, stdin=subprocess.DEVNULL)
                    except OSError:
                        accepted = False
                proc.stdin.write("match\n" if accepted else "stop\n")
                proc.stdin.flush()
            else:
                print(line.strip(), flush=True)
        rc = proc.wait()
        if probe is not None:
            try:
                status = probe.wait(timeout=18)
            except subprocess.TimeoutExpired:
                probe.kill()
                probe.wait()
                status = 1
            print(f"sched status={status}", flush=True)
            rc = rc or status
        raise SystemExit(rc or int(not accepted))


if __name__ == "__main__":
    main()
