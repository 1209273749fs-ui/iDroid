"""Offline report for one serialized TM_SIGNALS relay run, not panel FPS."""
from pathlib import Path
import statistics
import sys


def report(lines):
    exports, frames, slots, vk = [], [], [], []
    for line in lines:
        if line.startswith("tmvk "):
            vk.append(tuple(map(int, line.split()[1:])))
        elif line.startswith("export_ns "):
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
    if vk:
        if len(vk) != len(frames):
            raise ValueError("incomplete Vulkan trace")
        cohorts = {"first": [], "reuse": []}
        if len(set(map(len, vk))) != 1:
            raise ValueError("mixed Vulkan record formats")
        used = set()
        mapping = {}
        polls = {"first": [], "reuse": []}
        for record, queued, frame in zip(vk, exports, frames):
            slot, first, start, lock, enter, leave, export, signalled, waited, handoff, *extra = record
            if extra:
                if len(extra) != 1 or extra[0] not in (0, 1, 2):
                    raise ValueError("invalid producer poll")
                polls["first" if first else "reuse"].append((extra[0], signalled, handoff-export))
            if not (0 < start <= lock <= enter <= leave <= export == queued <= handoff <= frame[1]):
                raise ValueError("Vulkan timestamps out of order")
            if first != int(slot not in used) or signalled not in (0, 1) or waited not in (0, 1):
                raise ValueError("unexpected slot transition or fence error")
            if not 0 <= slot < 8:
                raise ValueError("invalid Vulkan slot")
            used.add(slot)
            cohorts["first" if first else "reuse"].append((
                lock-start, enter-lock, leave-enter, export-leave, handoff-export, frame[2]-export,
                signalled, waited, frame[1]-handoff, frame[4]-export))
        for name, rows in cohorts.items():
            if not rows:
                continue
            if polls[name]:
                if len(polls[name]) != len(rows):
                    raise ValueError("inconsistent producer polls")
                early = [dt for external, internal, dt in polls[name] if external and not internal]
                print(name, "external_before_internal", len(early), "median_probe_us",
                      round(statistics.median(early)/1000) if early else None)
            columns = list(zip(*rows))
            # Includes IPC, import and render submission. Completion uses the
            # first compositor output fence, before any verification readback.
            for label, values in zip(("handoff_to_submit", "export_to_output"), columns[8:]):
                print(name, label, "median_us", round(statistics.median(values)/1000),
                      "max_us", round(max(values)/1000),
                      "over_16ms", sum(dt > 16_000_000 for dt in values))
            print(name, len(rows), "signalled", sum(columns[6]), "waited", sum(columns[7]))
            for label, values in zip(("schedule", "lock", "submit", "export", "probe", "signal_offset"), columns):
                print(label, "median_us", round(statistics.median(values)/1000),
                      "max_us", round(max(values)/1000))
    if slots:
        if len(slots) != len(samples):
            raise ValueError("missing slot records")
        seen = {}
        groups = {"initial": [], "new": [], "reuse": []}
        for n, (index, slot, use, dst) in enumerate(slots):
            if index != n or not 0 <= slot < 8 or dst < 0 or use != seen.get(slot, 0) + 1:
                raise ValueError("unexpected slot history")
            if vk:
                source = vk[n][0]
                if mapping.setdefault(source, slot) != slot or len(set(mapping.values())) != len(mapping):
                    raise ValueError("producer and receiver disagree on buffer reuse")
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
