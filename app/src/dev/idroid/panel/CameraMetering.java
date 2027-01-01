// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

/** A tap region relative to the active array's top left. */
final class CameraMetering {
    static final int CLEAR_POINT = 2;

    // Lives with the socket client across Camera2 session restarts.
    static final class Point {
        int command, cropWidth, cropHeight;
        private long started = -1;

        // One iOS tap can send both windows and AutoFocusNow, all for the very same crop.
        boolean repeating(int value, int width, int height, int degrees, long now) {
            return started >= 0 && now >= started && now - started < 80 && command == value
                    && cropWidth == width && cropHeight == height && rotation == degrees;
        }

        void startedAt(long now) { started = now; }
        int rotation;  // how the picture that was tapped was turned

        void update(int value, int width, int height) {
            started = -1;
            command = value == CLEAR_POINT ? 0 : value;
            cropWidth = width;
            cropHeight = height;
        }

        boolean hasPoint() { return command != 0; }
    }

    final int left, top, size;

    /**
     * The same where the picture tapped was turned by `live` but fitted into the shape that turning
     * by `wire` gives (CameraYuv.copyFitted, a foldable folded since the stream opened): of the
     * turned picture its middle part, scaled. `readerW` and `readerH` are the camera's own.
     */
    static CameraMetering fitted(int sensorW, int sensorH, int readerW, int readerH, int wire, int live,
                                 int cropW, int cropH, int point) {
        int outW = wire % 180 == 0 ? readerW : readerH, outH = wire % 180 == 0 ? readerH : readerW;
        int w = live % 180 == 0 ? readerW : readerH, h = live % 180 == 0 ? readerH : readerW;
        double scale = Math.min((double) w / outW, (double) h / outH);
        return new CameraMetering(sensorW, sensorH, w, h, (int) Math.round(Math.min(outW, cropW) * scale),
                (int) Math.round(Math.min(outH, cropH) * scale), live, point);
    }

    static boolean hasMode(int[] modes, int wanted) {
        if (modes != null) for (int mode : modes) if (mode == wanted) return true;
        return false;
    }

    CameraMetering(int sensorW, int sensorH, int width, int height,
                   int cropW, int cropH, int rotation, int point) {
        // Match fill_nv12's even origin in the delivered image.
        cropW = Math.min(width, cropW);
        cropH = Math.min(height, cropH);
        int x = ((width - cropW) / 2) & ~1, y = ((height - cropH) / 2) & ~1;
        double u = ((point >> 3) & 15) / 15.0, v = (point & 7) / 7.0;
        // Undo scaler or software rotation for both the crop and the tap.
        for (int angle = rotation; angle > 0; angle -= 90) {
            int oldX = x, oldWidth = width, oldCrop = cropW;
            x = y;
            y = oldWidth - oldX - oldCrop;
            width = height;
            height = oldWidth;
            cropW = cropH;
            cropH = oldCrop;
            double oldU = u;
            u = v;
            v = 1 - oldU;
        }
        // Camera2 center-crops the active array to the stream aspect.
        double scale = Math.min((double)sensorW / width, (double)sensorH / height);
        size = Math.max(1, (int)Math.min(Math.min(sensorW, sensorH) / 8, Math.min(cropW, cropH) * scale));
        left = origin(sensorW, width, x, cropW, scale, u);
        top = origin(sensorH, height, y, cropH, scale, v);
    }

    private int origin(int sensor, int frame, int offset, int crop, double scale, double tap) {
        double start = (sensor - frame * scale) / 2 + offset * scale;
        double span = crop * scale;
        double position = start + Math.max(0, Math.min(span - size, tap * span - size / 2.0));
        return Math.max(0, Math.min(sensor - size, (int)Math.round(position)));
    }
}
