// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

import android.os.Build;
import android.view.Display;
import android.view.Surface;
import android.view.SurfaceControl;
import android.view.SurfaceView;

/**
 * The panel's pictures with no copy (app/jni/display.c, kernel/display_link.h): the buffers the
 * GPU drew them into, set on a layer over the panel's view. Where the device or the system
 * has none of it (no library, Android before 10), nothing here does anything and the panel
 * shows the frames the panel link brings.
 */
final class DisplayLink {
    // The native display presents one panel. A previous Activity can destroy its surface
    // after the replacement has attached (for example after installing an update).
    private static volatile PanelView owner;
    private static boolean retryLocalAttach;
    // placeLayer and draw snapshot under the view lock, then race for this
    // monitor. A newer fade must not discard an outstanding geometry update.
    private static long alphaOrder, panelOrder;

    /** Whether this device has it. */
    static final boolean LOADED = load();

    private static boolean load() {
        try {
            System.loadLibrary("idroidpanel");
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    /** The surface the layer lies on, or null when there is none. */
    static synchronized void surface(PanelView view, Surface surface) {
        surface(view, view, surface);
    }

    /**
     * The surface the layer lies on, drawn by target: the panel's own view, or another
     * SurfaceView that shows the panel elsewhere (an external display). The panel view stays
     * the owner either way; the layer's parent is the target's, so it lands on that display.
     */
    static synchronized void surface(PanelView view, SurfaceView target, Surface surface) {
        if (!LOADED || (surface == null && owner != view)) return;
        if (owner != view) alphaOrder = panelOrder = 0;
        owner = surface == null ? null : view;
        // The canvas buffer can still be cropped to the cover screen after unfolding.
        // Parent the GPU layer to the target view alongside the canvas, not inside that crop.
        SurfaceControl parent = surface != null && target != null && Build.VERSION.SDK_INT >= 34
                ? target.getSurfaceControl() : null;
        boolean attached = setSurface(surface, parent != null && parent.isValid() ? parent : null,
                WatchActivity.companion);
        retryLocalAttach = !attached && surface != null && target == view;
    }

    // A parent or child allocation can fail during creation. Retry once at
    // the first valid resize, without reparenting a healthy or external layer.
    static synchronized void retryLocal(PanelView view, Surface surface) {
        if (!retryLocalAttach || view != owner || surface == null || !surface.isValid()) return;
        surface(view, view, surface);
        retryLocalAttach = false;
    }

    /** The panel's rectangle on that surface, its quarter-turn rotation from portrait, and whether it is on. */
    static synchronized void panel(PanelView view, long order, int left, int top, int width, int height,
                                   int quarterTurns, boolean on) {
        if (view != owner || order <= panelOrder) return;
        panelOrder = order;
        setPanel(left, top, width, height, quarterTurns, on);
    }

    /** How much the layer shows, from 0 (hidden: what is under it shows) to 1. */
    static synchronized void alpha(PanelView view, long order, float alpha) {
        if (view != owner || order <= alphaOrder) return;
        alphaOrder = order;
        setAlpha(alpha);
    }

    /** Hardware cursor overlay pixels (RGBA8888). */
    static synchronized void cursorImage(PanelView view, int width, int height, byte[] rgba) {
        if (LOADED && view == owner) setCursorImage(width, height, rgba);
    }

    /** Hardware cursor overlay rectangle in panel pixels and whether it shows. */
    static synchronized void cursorPos(
            PanelView view, int x, int y, int w, int h, int panelW, int panelH, boolean visible) {
        if (LOADED && view == owner) setCursorPos(x, y, w, h, panelW, panelH, visible);
    }

    /**
     * Whether a system listens at the panel link's Unix socket at path (Kernel.panelAnswers),
     * found without waiting. Only where the library is loaded.
     */
    static boolean listening(String path) {
        return LOADED && listeningNative(path);
    }

    /**
     * Whether no process has this abstract SOCK_SEQPACKET socket ("@name") any more: a GPU host's,
     * which is not disturbed by the question. False where that cannot be told.
     */
    static boolean nobodyListens(String name) {
        return LOADED && name.startsWith("@") && nobodyListensNative(name);
    }

    /** How many frames the layer has been given, all told (0 where there is no layer). */
    static long frames() {
        return LOADED ? frameCount() : 0;
    }

    /**
     * The size of the picture the host's frames carry, as the last one said it: width in the
     * high half of the long, height in the low, 0 where none has come. Under hardware rendering
     * no frame reaches the panel's bitmap, so this is where its layout learns the panel's shape.
     */
    static long frameSize() {
        return LOADED ? frameSizeNative() : 0;
    }

    /** Whether a buffer has latched since the last hide. This does not measure visible pixels. */
    static synchronized boolean onScreen(PanelView view) {
        return LOADED && view == owner && onScreenNative();
    }

    /** The row-major 3x3 display colour matrix baked into the GPU layer's current frame, or null. */
    static synchronized float[] bakedColor(PanelView view) {
        return LOADED && view == owner ? bakedColorNative() : null;
    }

    /** The physical display's live presented refresh rate (bounded by its active mode), for ADPF targets. */
    static void displayRefreshRate(int displayId, float modeHz, float liveHz, boolean capped) {
        if (LOADED && (modeHz > 0f || liveHz > 0f)) setDisplayRefreshRate(displayId, modeHz, liveHz, capped);
    }

    /**
     * Called from the link's thread when the pictures' size is new (its first, or another);
     * the panel lays out again by it. The main thread's, where there is one to post to.
     */
    private static void onFrameSize() {
        PanelView view = owner;
        if (view != null) view.post(view::layoutByFrameSize);
    }

    /** Called when the layer's first frame transaction completes on SurfaceFlinger. */
    private static void onLayerShown() {
        PanelView view = owner;
        if (view != null) view.post(view::onLayerShown);
    }

    /** Called when GPU display-colour ownership changes on the active layer (API 29-33 fallback). */
    private static void onColorApplied() {
        PanelView view = owner;
        if (view != null) view.post(view::syncColorTransform);
    }

    /**
     * Called synchronously on the display-link thread (API 34+) when colour ownership or the baked
     * matrix changes so parent SurfaceControl colour/corner-radius changes commit atomically with
     * the incoming GPU buffer or visibility transaction.
     */
    private static boolean applyWithColor(float[] baked, long nativeCtx) {
        PanelView view = owner;
        if (view == null) return false;
        return view.applyWithColor(baked, nativeCtx);
    }

    static native boolean commitNativeTx(long nativeCtx, SurfaceControl.Transaction tx);

    /** How many pictures a second the layer gets at most: what it asks the screen to refresh at. */
    static synchronized void frameRate(PanelView view, float hz) {
        frameRate(view, hz, hz);
    }

    /** Same as {@link #frameRate(PanelView, float)}, also passing the guest's nominal boot cadence. */
    static synchronized void frameRate(PanelView view, float hz, float guestHz) {
        if (view == owner) setFrameRate(hz, guestHz);
    }

    static synchronized void press(PanelView view, int guestHz) {
        if (view != owner || Build.VERSION.SDK_INT < 31) return;
        Display d = view.getDisplay();
        onPress(ScrollPacing.retouchPeriodNanos(guestHz, d == null ? 0 : d.getRefreshRate()));
    }

    private static native void onPress(long periodNanos);

    /** Renewed as the finger moves. Only wait for a commit when the two clocks match. */
    static synchronized void drag(PanelView view, int guestHz) {
        if (view != owner || Build.VERSION.SDK_INT < 31) return;
        Display d = view.getDisplay();
        float hz = d == null ? 0 : d.getRefreshRate();
        setPacing(ScrollPacing.dragWaitNanos(guestHz, hz), ScrollPacing.STOPPED_MS * 1_000_000L, true);
    }

    /** No end-of-scroll event on the link. Cover the fast part after a flick. */
    static synchronized void fling(PanelView view, boolean start) {
        if (view != owner || Build.VERSION.SDK_INT < 31) return;
        Display d = start ? view.getDisplay() : null;
        // Use the screen's rate at lift, not the guest's (which can be higher).
        long period = d == null ? 0 : Math.round(1e9 / Math.max(60, d.getRefreshRate()));
        setPacing(period, 1_250_000_000L, false);
    }

    /**
     * Whether a frame is given to Android only once the GPU has drawn the one before it
     * (display.c, await_drawn). Off until this is called.
     */
    static void awaitDrawn(boolean on) {
        if (LOADED) setAwaitDrawn(on);
    }

    private static native void setAwaitDrawn(boolean on);

    private static native void setPacing(long periodNanos, long durationNanos, boolean drag);

    private static native boolean setSurface(Surface surface, SurfaceControl parent, boolean companion);

    private static native void setFrameRate(float hz, float guestHz);

    private static native void setAlpha(float alpha);

    private static native long frameCount();

    private static native long frameSizeNative();

    private static native boolean onScreenNative();

    private static native float[] bakedColorNative();

    private static native boolean listeningNative(String path);

    private static native boolean nobodyListensNative(String name);

    private static native void setPanel(int left, int top, int width, int height, int quarterTurns, boolean on);

    private static native void setCursorImage(int width, int height, byte[] rgba);

    private static native void setCursorPos(
            int x, int y, int w, int h, int panelW, int panelH, boolean visible);

    private static native void setDisplayRefreshRate(int displayId, float modeHz, float liveHz, boolean capped);

    private DisplayLink() {}
}
