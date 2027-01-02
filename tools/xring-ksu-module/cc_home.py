# SPDX-License-Identifier: GPL-3.0-or-later
"""Run one guarded inner-screen trial against a locally vetted coarse home grid."""
import argparse
import io
import re
import subprocess
import time
from PIL import Image, ImageChops, ImageStat


def coarse(image):
    return image.convert("RGB").resize((40, 28), Image.Resampling.BOX)


def matches(ref, frame, *, diagnose=False):
    if frame.size != (2364, 1672):
        if diagnose:
            print("grid: wrong geometry", flush=True)
        return False
    return matches_grid(ref, coarse(frame), diagnose=diagnose)


def matches_grid(ref, grid, *, diagnose=False):
    diff = ImageChops.difference(ref, grid)
    # Reject uniform references and local changes hidden by a global average.
    spread = min(ImageStat.Stat(ref).stddev)
    mean = max(ImageStat.Stat(diff).mean)
    changed = sum(max(diff.getpixel((x, y))) > 40
                  for y in range(diff.height) for x in range(diff.width))
    if diagnose:
        print(f"grid: spread={spread:.2f} mean={mean:.2f} changed={changed}", flush=True)
    return spread > 25 and mean < 6 and changed <= 10


def capture(adb):
    data = subprocess.check_output(adb + ["exec-out", "screencap", "-p"], timeout=3)
    with Image.open(io.BytesIO(data[data.index(b"\x89PNG"):])) as frame:
        if frame.size != (2364, 1672):
            raise ValueError("wrong geometry")
        return coarse(frame)


def assess_pair(ref, first, second):
    # A later recovery never overrides an earlier mismatch. Motion in the
    # middle of a dark frame is not proof of a spinner, or of a usable UI.
    if any(im.size != (40, 28) or im.mode != "RGB" for im in (ref, first, second)):
        return "invalid"
    if all(matches_grid(ref, im) for im in (first, second)):
        return "home" if matches_grid(first, second) else "unstable"
    if all(max(ImageStat.Stat(im).mean) < 8 for im in (first, second)):
        delta = ImageChops.difference(first, second)
        inside = max(hi for _, hi in delta.crop((15, 9, 25, 19)).getextrema())
        return "dark-center-change" if inside >= 2 else "dark-unconfirmed"
    return "mismatch"


def check(adb, ref):
    first = capture(adb)
    time.sleep(0.35)
    second = capture(adb)
    status = assess_pair(ref, first, second)
    print("grid:", status, flush=True)
    return status == "home"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("transport", type=int)
    parser.add_argument("digest")
    parser.add_argument("reference")
    parser.add_argument("mode", choices=["verify", "short", "bounded", "pace", "exact", "events", "pause", "reserve", "split", "layers", "drag300", "drag600"])
    parser.add_argument("--sched", help="exclusive local numeric trace file, unprivileged probe")
    parser.add_argument("--io-digest", help="opt in to root read_bytes with pinned probe SHA256")
    parser.add_argument("--initial-reference", help="separately vetted coarse grid before restart")
    args = parser.parse_args()
    if args.io_digest is not None and (not args.sched or not re.fullmatch("[0-9a-f]{64}", args.io_digest)):
        parser.error("need --sched and valid probe digest")
    if not re.fullmatch("[0-9a-f]{64}", args.digest):
        parser.error("invalid digest")
    adb = ["adb", "-t", str(args.transport)]
    if args.mode == "verify":
        if args.sched or args.initial_reference or args.io_digest:
            parser.error("verification accepts only one reference and no tracing")
        def foreground():
            state = subprocess.check_output(adb + ["shell", "dumpsys window | grep mCurrentFocus"],
                                            timeout=5, text=True)
            windows = [line for line in state.splitlines() if "Window{" in line]
            return len(windows) == 1 and "dev.idroid.panel/dev.idroid.panel.MainActivity}" in windows[0]
        apk = subprocess.check_output(adb + ["shell", "pm path dev.idroid.panel"], text=True,
                                      timeout=5).strip()
        if not re.fullmatch(r"package:/[A-Za-z0-9_./=~+-]+/base[.]apk", apk):
            raise SystemExit("unexpected APK path")
        checksum = subprocess.check_output(adb + ["shell", "sha256sum", apk[8:]],
                                           text=True, timeout=15).split()
        if not checksum or checksum[0] != args.digest or not foreground():
            raise SystemExit("wrong APK or foreground")
        with Image.open(args.reference) as image:
            if image.size != (40, 28):
                raise SystemExit("expected a vetted coarse reference")
            if not check(adb, image.convert("RGB")) or not foreground():
                raise SystemExit("home not confirmed")
        return
    with Image.open(args.reference) as image:
        ref = coarse(image)
    initial = ref
    if args.initial_reference:
        with Image.open(args.initial_reference) as image:
            initial = coarse(image)
    try:
        verified = check(adb, initial)
    except (ValueError, OSError, subprocess.SubprocessError):
        verified = False
    if not verified:
        raise SystemExit("initial home mismatch")
    cmd = f"sh /data/local/tmp/cctrace2313/cc_copy.sh {args.digest} {args.mode} grid"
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
                            path = "/data/local/tmp/cctrace2313/cc_sched"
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
