"""Offline report for one serialized TM_SIGNALS relay run, not panel FPS."""
from pathlib import Path
import statistics
import sys


def report(lines):
    exports, frames, slots = [], [], []
    for line in lines:
        if line.startswith("export_ns "):
            exports.append(int(line.split()[1]))
        elif line.startswith("slots "):
            slots.append(tuple(map(int, line.split()[1:])))
        elif line.startswith("signals "):
            frames.append(tuple(map(int, line.split()[1:])))
    if not frames or len(exports) != len(frames):
        raise ValueError("incomplete trace or paused draws without matching exports")
    samples = []
    for expected, (queued, frame) in enumerate(zip(exports, frames)):
        index, submitted, ready, observed, done, finished = frame
        if index != expected or not (0 < queued <= submitted <= observed <= finished):
            raise ValueError("unexpected frame order or clock")
        if not (0 < ready <= observed and ready <= done <= finished):
            raise ValueError("missing or inconsistent fence timestamps")
        # A producer may finish before export. Do not invent a negative wait.
        samples.append((max(0, ready - queued), max(0, ready - submitted),
                        observed - max(ready, submitted), finished - observed))
    if slots:
        if len(slots) != len(samples):
            raise ValueError("missing slot records")
        seen = {}
        groups = {"initial": [], "new": [], "reuse": []}
        for n, (index, slot, use, dst) in enumerate(slots):
            if index != n or not 0 <= slot < 8 or dst < 0 or use != seen.get(slot, 0) + 1:
                raise ValueError("unexpected slot history")
            seen[slot] = use
            group = "initial" if not n else "new" if use == 1 else "reuse"
            # Signed offset to the record taken after export, not a duration.
            groups[group].append(frames[n][2] - exports[n])
        for group, offsets in groups.items():
            if offsets:
                print(group, len(offsets), "already_signalled", sum(t <= 0 for t in offsets),
                      "signed_offset_us", round(statistics.median(offsets) / 1000))
    print("frames", len(samples))
    for name, column in zip(("export_to_ready", "input_pending", "observation_lag",
                             "remaining_output_wait"), zip(*samples)):
        print(name, "median_us", round(statistics.median(column) / 1000),
              "max_us", round(max(column) / 1000), "frame", column.index(max(column)))


if __name__ == "__main__":
    report(Path(sys.argv[1]).read_text(encoding="utf-8").splitlines())
