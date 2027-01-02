// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.PixelFormat;
import android.media.Image;
import android.media.ImageReader;
import android.view.Surface;
import java.io.File;
import java.io.IOException;

public class RunGuest {
    private static boolean verify(ImageReader reader, int[] atlas, int index) throws IOException {
        Bitmap tile = Bitmap.createBitmap(atlas, index * 256, 32, 32, 8, Bitmap.Config.ARGB_8888);
        Surface surface = reader.getSurface();
        // Standalone app_process has no Activity managing HWUI worker teardown.
        // Use the CPU canvas here. Gate exercises hardware drawing in an Activity.
        Canvas canvas = surface.lockCanvas(null);
        try { canvas.drawBitmap(tile, 0, 0, null); }
        finally { surface.unlockCanvasAndPost(canvas); }
        long start = System.nanoTime();
        for (;;) {
            try (Image image = reader.acquireNextImage()) {
                if (image != null) {
                    Image.Plane plane = image.getPlanes()[0];
                    java.nio.ByteBuffer pixels = plane.getBuffer();
                    for (int y = 0; y < 8; ++y) for (int x = 0; x < 32; ++x) {
                        int off = y * plane.getRowStride() + x * plane.getPixelStride();
                        if ((pixels.get(off) & 255) != x * 8 || (pixels.get(off + 1) & 255) != y * 32 ||
                                (pixels.get(off + 2) & 255) != index * 16 || pixels.get(off + 3) != -1)
                            throw new AssertionError("wrong surface pixels " + index);
                    }
                    return true;
                }
            }
            if (System.nanoTime() - start >= 1000000000L) throw new IOException("surface timeout");
            android.os.SystemClock.sleep(1);
        }
    }

    public static void main(String[] args) throws Exception {
        File parent = new File(args[0]);
        if (parent.list().length != 0) throw new AssertionError("expected empty test directory");
        for (int i = 2; i < args.length; ++i) {
            boolean ok;
            try (ImageReader reader = ImageReader.newInstance(32, 8, PixelFormat.RGBA_8888, 2)) {
                int[] frame = GuestTrial.run(parent, new File(args[1]), new File(args[i]),
                        (atlas, index) -> verify(reader, atlas, index));
                ok = frame != null && frame.length == 4096 && frame[0] == 0xff000000 && frame[4095] == 0xfff8e0f0;
            } catch (IOException ex) {
                ok = false;
            }
            if (ok != (i == 2) || parent.list().length != 0)
                throw new AssertionError("trial or cleanup failed " + i);
        }
        System.out.println("Guest trial and cleanup passed: " + (args.length - 2));
    }
}
