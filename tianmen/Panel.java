// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import android.view.Surface;

// The UI owns the layer. The guest worker only sees its generation number.
final class Panel {
    static final boolean available;
    static {
        boolean ok = false;
        if (android.os.Build.VERSION.SDK_INT >= 36) {
            try {
                System.loadLibrary("tmpanel");
                ok = true;
            } catch (UnsatisfiedLinkError ignored) {
                // A kernel-only build keeps the hardware Canvas path.
            }
        }
        available = ok;
    }
    static native long open(Surface surface);
    static native void close(long generation);
    static native boolean draw(long generation, java.nio.ByteBuffer page, int frame, int width, int height, boolean vulkan, boolean full);
    static native long stats();
}
