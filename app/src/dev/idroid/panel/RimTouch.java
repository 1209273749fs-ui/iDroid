// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

/**
 * A finger that comes down in the band at the top or bottom rim (PanelView.atRim) is one of two
 * things: a swipe in over the edge, which iOS takes for one only where it begins at the edge, or
 * a tap on a control iOS draws there (the Home Screen's edit buttons, the wallpaper editor's,
 * the keyboard's bottom row: #2525), which has to reach iOS where the finger is. Which one shows
 * once the finger moves or lifts, so its touch-down waits until then: moved past the touch slop,
 * it comes down at the edge, at the time it came down; lifted, or held still for HOLD_MS, where
 * it is. Only a finger alone on the glass waits: a swipe over an edge has one, and the fingers
 * of a tap or a pinch with two come down in the order they did, each where it is.
 */
abstract class RimTouch implements Runnable {
    /**
     * How long a finger held still in the band waits to be taken for a press where it is. Its
     * touch-down then says when the finger came down, and ikernel believes a time up to 250 ms
     * old (mach_time_of): the wait stays well under that, the way to iOS being part of it.
     */
    static final long HOLD_MS = 150;

    private int finger = -1;  // the finger held, -1: none
    private long at;
    private float x, y, edgeX, edgeY, slop;

    /** Sends iOS a finger's touch-down, with the time of its first sample. */
    abstract void down(int finger, long nanos, float x, float y);

    /** Starts (true) or stops (false) the HOLD_MS timer, which calls run(). */
    abstract void delay(boolean start);

    /**
     * A finger comes down at (x, y), at the time nanos. rimY: the edge it would be taken to,
     * or y itself where it is not in a rim's band. slop: how far it moves before it moves.
     * alone: no other finger is down.
     */
    void begin(int f, long nanos, float x, float y, float rimY, float slop, boolean alone) {
        begin(f, nanos, x, y, x, rimY, slop, alone);
    }

    /**
     * Overload supporting both horizontal (rimX) and vertical (rimY) rim bands.
     */
    void begin(int f, long nanos, float x, float y, float rimX, float rimY, float slop, boolean alone) {
        others();
        if ((rimX == x && rimY == y) || !alone) {
            down(f, nanos, x, y);
            return;
        }
        finger = f;
        at = nanos;
        this.x = x;
        this.y = y;
        edgeX = rimX;
        edgeY = rimY;
        this.slop = slop;
        delay(true);
    }

    /** A sample of finger f at (x, y): false while it is held, so iOS is not sent it. */
    boolean move(int f, float x, float y) {
        if (f != finger) return true;
        float dx = x - this.x, dy = y - this.y;
        if (dx * dx + dy * dy <= slop * slop) return false;
        boolean hasX = edgeX != this.x;
        boolean hasY = edgeY != this.y;
        boolean inwardX = hasX && (edgeX < this.x ? dx > 0f : dx < 0f);
        if (hasX && !hasY) {
            // Left/side edge: only snap on inward horizontal swipe so vertical scrolling near the edge is untouched.
            if (inwardX && Math.abs(dx) >= Math.abs(dy)) release(edgeX, this.y, true);
            else release(this.x, this.y, true);
        } else if (hasX && hasY) {
            // Corner: pick horizontal edge snap if clearly swiping inward horizontally; otherwise keep vertical rim.
            if (inwardX && Math.abs(dx) > Math.abs(dy)) release(edgeX, this.y, true);
            else release(this.x, edgeY, true);
        } else {
            release(this.x, edgeY, true);  // top/bottom swipe: came in over the edge
        }
        return true;
    }

    /** Only a held, single bottom-edge finger with enough inward travel may become Home. */
    boolean finishSwipe(int f, float px, float py) {
        if (finger != f || edgeY <= y || y - py <= slop || y - py <= Math.abs(px - x)) return false;
        return move(f, px, py);
    }

    /** Finger f lifts: held, it was a tap where it came down. */
    void up(int f) {
        if (f == finger) release(x, y, true);
    }

    /** Finger f's touch is cancelled: true if iOS never heard of it, and has none to cancel. */
    boolean cancel(int f) {
        if (f != finger) return false;
        finger = -1;
        delay(false);
        return true;
    }

    /** The connection to iOS is gone, and its fingers with it: iOS hears nothing of the one held. */
    void reset() {
        finger = -1;
        delay(false);
    }

    /** Another finger comes down: the held one is no swipe over an edge, and comes down where it is. */
    void others() {
        if (finger >= 0) release(x, y, true);
    }

    /** HOLD_MS have passed with the finger still: a press where it is. */
    @Override public void run() {
        if (finger >= 0) release(x, y, false);
    }

    private void release(float atX, float atY, boolean stopTimer) {
        int f = finger;
        finger = -1;
        if (stopTimer) delay(false);
        down(f, at, atX, atY);
    }
}
