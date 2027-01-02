// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import android.view.Surface;

// Keep the launcher component and JNI symbols stable across upgrades.
public final class Gate extends Field {
    static native int claim(String root);
    static native void release(int fd);
    static native long extent(Surface surface);
    static native boolean checkKernel(int lock, String root, String binary);
}
