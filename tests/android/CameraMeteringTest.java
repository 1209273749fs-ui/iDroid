// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

public final class CameraMeteringTest {
    private static void check(int rotation, int crop, int point, int left, int top) {
        boolean swap = rotation % 180 != 0;
        CameraMetering box = new CameraMetering(4096, 3072, swap ? 1080 : 1920, swap ? 1920 : 1080,
                swap ? 1080 : crop, swap ? crop : 1080, rotation, point);
        if (box.left != left || box.top != top || box.size != 384)
            throw new AssertionError(box.left + "," + box.top + " size " + box.size);
    }

    public static void main(String[] args) {
        // All 16 x 8 positions emitted by the provider, including bottom corners,
        // before and after folding with a stream of the original orientation.
        for (int wire = 0; wire < 360; wire += 90)
            for (int live = 0; live < 360; live += 90)
                for (int cmd = 128; cmd <= 255; ++cmd) {
                    boolean vertical = wire % 180 != 0;
                    CameraMetering b = CameraMetering.fitted(4096, 3072, 1920, 1080, wire, live,
                            vertical ? 1080 : 1440, vertical ? 1440 : 1080, cmd);
                    if (b.size <= 0 || b.left < 0 || b.top < 0 ||
                            b.left + b.size > 4096 || b.top + b.size > 3072)
                        throw new AssertionError("point outside sensor " + wire + "/" + live + "/" + cmd);
                }

        // onConfigured reuses this same client state after pause/resume.
        CameraMetering.Point tap = new CameraMetering.Point();
        tap.update(255, 1920, 1080);
        tap.startedAt(101);
        if (!tap.repeating(255, 1920, 1080, 0, 180) || tap.repeating(255, 1920, 1080, 0, 181)
                || tap.repeating(254, 1920, 1080, 0, 110) || tap.repeating(255, 1920, 1080, 90, 110)
                || tap.repeating(255, 1440, 1080, 0, 110)) throw new AssertionError("repeat window");
        tap.update(CameraMetering.CLEAR_POINT, 0, 0);
        if (tap.repeating(255, 1920, 1080, 0, 110)) throw new AssertionError("clear");
        CameraMetering.Point point = new CameraMetering.Point();
        point.update(196, 1440, 1080);
        if (!point.hasPoint()) throw new AssertionError("real center tap lost");
        point.update(2, 0, 0);
        if (point.hasPoint() || point.cropWidth != 0 || point.cropHeight != 0)
            throw new AssertionError("reopen would replay a cleared point");

        check(0, 1920, 128, 0, 384);
        check(0, 1920, 255, 3712, 2304);
        // A second crop to 4:3 excludes another 512 sensor columns on each side.
        check(0, 1440, 128, 512, 384);
        check(90, 1440, 128, 512, 2304);
        check(180, 1440, 128, 3200, 2304);
        check(270, 1440, 128, 3200, 384);
        // Not folded since: the same as without the fitting.
        for (int turn = 0; turn < 360; turn += 90)
            for (int wire = turn % 180; wire < 360; wire += 180) {
                boolean side = turn % 180 != 0;
                CameraMetering a = new CameraMetering(4096, 3072, side ? 1080 : 1920, side ? 1920 : 1080,
                        side ? 1080 : 1440, side ? 1440 : 1080, turn, 200);
                CameraMetering b = CameraMetering.fitted(4096, 3072, 1920, 1080, wire, turn,
                        side ? 1080 : 1440, side ? 1440 : 1080, 200);
                if (a.left != b.left || a.top != b.top || a.size != b.size) throw new AssertionError("turn " + turn);
            }
        // Opened on its side (1080x1920 to iOS), shown upright since: the middle 608 of 1920 columns.
        // The taps at both ends of a row are as far apart on the sensor as that part is wide.
        int far = 128 | 15 << 3 | 3, near = 128 | 3;
        CameraMetering l = CameraMetering.fitted(4096, 3072, 1920, 1080, 90, 0, 1080, 1920, near);
        CameraMetering r = CameraMetering.fitted(4096, 3072, 1920, 1080, 90, 0, 1080, 1920, far);
        double part = 608 * 4096 / 1920.0;
        if (Math.abs(l.left - (4096 - part) / 2) > 3 || Math.abs(r.left + r.size - (4096 + part) / 2) > 3 || l.top != r.top)
            throw new AssertionError("fitted " + l.left + " to " + (r.left + r.size));
        if (!CameraMetering.hasMode(new int[]{4, 1}, 1) || CameraMetering.hasMode(new int[]{4}, 1)
                || CameraMetering.hasMode(null, 1)) throw new AssertionError();
    }
}
