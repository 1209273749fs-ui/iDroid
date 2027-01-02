// SPDX-License-Identifier: GPL-3.0-or-later
// Independent shell fixture, never packaged. Exercise the APK's actual JNI
// exports using an empty shell-owned directory and a synthetic BufferQueue.
package dev.tianmen.duo.lab;

import android.graphics.SurfaceTexture;
import android.view.Surface;

public final class Gate {
    private static native int claim(String path);
    private static native void release(int fd);
    private static native long extent(Surface surface);

    public static void main(String[] args) {
        System.load(args[0]);
        int first = claim(args[1]);
        if (first < 0 || claim(args[1]) >= 0 || claim(args[2]) >= 0)
            throw new AssertionError("root isolation");
        release(first);
        int reopened = claim(args[1]);
        if (reopened < 0) throw new AssertionError("reopen");
        release(reopened);
        SurfaceTexture queue = new SurfaceTexture(false);
        Surface surface = new Surface(queue);
        try {
            for (int[] size : new int[][]{{2364,1672},{1672,2364},{1080,2400},{1,1}}) {
                queue.setDefaultBufferSize(size[0], size[1]);
                long got = extent(surface);
                if ((got >>> 32) != size[0] || (int)got != size[1])
                    throw new AssertionError("extent");
            }
        } finally {
            surface.release();
            queue.release();
        }
        System.out.println("Tianmen JNI: contention, symlink, reopen and 4 window extents OK");
    }
}
