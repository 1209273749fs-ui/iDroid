"""Offline report for one serialized TM_SIGNALS relay run, not panel FPS."""
from pathlib import Path
import statistics
import sys


def recovery(lines, ring):
    """Validate a full-readback TM_CYCLE_TEST separately from timing."""
    lines = list(lines)

    def rows(key):
        return [tuple(map(int, line.split()[1:])) for line in lines if line.startswith(key + " ")]

    if ring not in (4, 8) or not {"CLIENT=0", "HOST=0", "64 ack"}.issubset(lines):
        raise ValueError("incomplete recovery")
    if any("mismatch" in line or "verification=strip" in line for line in lines):
        raise ValueError("invalid recovery image")
    for key in ("slots", "signals"):
        if [r[0] for r in rows(key)] != list(range(64)):
            raise ValueError("missing recovery frame")
    waits = rows("tmwait")
    retries = rows("tmretry")
    if waits:
        if len(waits) != len(retries):
            raise ValueError("partial wait history")
        for (slot, forced, first, second, code), (target, ok) in zip(waits, retries):
            if (slot != target or forced not in (0, 1) or min(first, second) < 0
                    or ok != int(code == 0)):
                raise ValueError("inconsistent wait outcome")
            # VK_TIMEOUT is 2. Do not count a device error as injected timeout.
            if (forced and code != 2) or (not forced and code):
                raise ValueError(f"unexpected slot {slot} result {code} after {(first+second)//1000} us")
    rejected = [slot for slot, ok in retries if not ok]
    if rejected != [1]*18:
        raise ValueError("unexpected rejections")
    received = 18 + ring
    if rows("tmcache") != [(received, received-16, received-16, 16)]:
        raise ValueError("incorrect receiver eviction")
    print("recovered", len(rejected), "frames", 64, "evicted", received-16)


def report(lines):
    exports, frames, slots, vk = [], [], [], []
    clocks, calls, kernels, freqs = [], [], {}, []
    retries = 0
    draws, parts = [], []
    pending, spans = {}, {}
    for line in lines:
        if line.startswith("tmretry "):
            slot, recovered = map(int, line.split()[1:])
            if not 0 <= slot < 8 or recovered != 1:
                raise ValueError("release rejected, exclude from normal timing")
            retries += 1
        if line.startswith("tmclock "):
            clocks.append(tuple(map(int, line.split()[1:])))
        elif line.startswith("tmcall "):
            calls.append(tuple(map(int, line.split()[1:])))
        elif line.startswith("tmkernel "):
            slot, start, end = map(int, line.split()[1:])
            if slot not in pending or pending[slot] in kernels or not 0 < start <= end:
                raise ValueError("invalid kernel timing")
            kernels[pending[slot]] = (start, end)
        elif line.startswith("tmfreq "):
            from decimal import Decimal
            _, a, b, hz, current, voltage = line.split()
            freqs.append((int(Decimal(a)*10**9), int(Decimal(b)*10**9), int(hz)))
        if line.startswith("parts "):
            parts.append(tuple(map(int, line.split()[1:])))
        if line.startswith("tmdraw "):
            draws.append(tuple(map(int, line.split()[1:])))
        if line.startswith("tmvk "):
            vk.append(tuple(map(int, line.split()[1:])))
            if draws:
                slot = vk[-1][0]
                if slot in pending:
                    raise ValueError("missing previous GPU time")
                pending[slot] = len(vk)-1
        elif line.startswith("tmprev "):
            slot, start, end = map(int, line.split()[1:])
            if slot not in pending or not 0 < start <= end:
                raise ValueError("unmatched or unavailable GPU time")
            spans[pending.pop(slot)] = (start, end)
        elif line.startswith("export_ns "):
            exports.append(int(line.split()[1]))
        elif line.startswith("slots "):
            slots.append(tuple(map(int, line.split()[1:])))
        elif line.startswith("signals "):
            frames.append(tuple(map(int, line.split()[1:])))
    if retries:
        print("release_retries_completed", retries)
    if not frames or len(exports) != len(frames):
        raise ValueError("incomplete trace or paused draws without matching exports")
    if kernels:
        if kernels.keys() != spans.keys():
            raise ValueError("incomplete kernel timings")
        print("max_kernel_span_us", max(b-a for a, b in kernels.values())//1000)
    if calls:
        if any(t <= 0 or dt < 0 or n <= 0 or min(cmd, waits) < 0
               for t, dt, n, cmd, waits in calls):
            raise ValueError("invalid driver call")
        print("runtime_submits", len(calls), "max_call_us", max(x[1] for x in calls)//1000)
    if clocks or freqs:
        if len(clocks) != 2 or clocks[0][2] >= clocks[1][0]:
            raise ValueError("missing clock anchors")
        offsets = []
        for a, boot, b in clocks:
            if not 0 < a <= b or b-a > 1_000_000 or boot < a:
                raise ValueError("uncertain anchor")
            offsets.append(boot-(a+b)//2)
        if abs(offsets[1]-offsets[0]) > 1_000_000:
            raise ValueError("possible suspend")
        # Uptime is truncated to centiseconds. Use only whole sample windows
        # inside the run and never assign a frequency to a particular draw.
        rates = [hz for a, b, hz in freqs if clocks[0][1] <= a <= b
                 and b+10_000_000 <= clocks[1][1] and hz > 0]
        if freqs and not rates:
            raise ValueError("no concurrent frequency samples")
        if rates:
            print("frequency_samples", len(rates), "median_hz", statistics.median(rates))
    if parts:
        if len(parts) != len(frames) or any(
                len(row) != 7 or row[0] != i or min(row[1:]) < 0
                for i, row in enumerate(parts)):
            raise ValueError("incomplete or invalid relay stage times")
        print("first_join_us", parts[0][1], "first_render_submit_us", parts[0][2])
        if len(parts) > 1:
            print("later_render_submit_median_us", statistics.median(x[2] for x in parts[1:]))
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
    if draws:
        if len(draws) != len(frames) or len(vk) != len(draws):
            raise ValueError("incomplete draw records")
        # Reacquire reports only the previous command for that slot.
        # Runtime maps the GPU interval onto host time. It excludes uploads.
        print("gpu_samples", len(spans), "unobserved", len(pending))
        for i, (start, end) in sorted(spans.items()):
            if frames[i][4] - vk[i][2] > 16_000_000:
                print("long_frame", i, "scheduled_to_gpu_us", (start-draws[i][1])//1000,
                      "gpu_span_us", (end-start)//1000, "gpu_end_to_output_us",
                      (frames[i][4]-end)//1000)
        delays, tails = [], []
        for (slot, scheduled, completed), producer, frame in zip(draws, vk, frames):
            if (len(producer) < 10 or producer[0] != slot or completed not in (0, 1)
                    or not producer[2] <= scheduled <= producer[3]):
                raise ValueError("invalid draw boundary")
            delays.append(producer[3] - scheduled)
            tails.append(max(0, frame[2] - producer[3]))
        print("completed_before_release", sum(d[2] for d in draws))
        for name, values in (("draw_status_wait", delays), ("release_to_input", tails)):
            print(name, "median_us", round(statistics.median(values)/1000),
                  "max_us", round(max(values)/1000), "over_16ms", sum(v > 16_000_000 for v in values))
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
    lines = Path(sys.argv[1]).read_text(encoding="utf-8").splitlines()
    if len(sys.argv) == 4 and sys.argv[2] == "--recovery":
        recovery(lines, int(sys.argv[3]))
    else:
        report(lines)
