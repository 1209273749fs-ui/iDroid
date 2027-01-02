// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/**
 * A finger that comes down beside the status icons, further in than the glass's rim, and goes
 * down: iOS opens Control Center for it all the same. ikernel tells the GPU's helper of a slide
 * in over the edge itself alone (motion.h), and one from here then had about half the clock.
 * In shares of the panel's view, for one finger.
 */
final class StatusPull {
    static final float HEIGHT = 0.08f;  // of the top, where such a pull begins
    static final float LEFT = 0.75f;    // and right of this
    static final float TRAVEL = 0.02f;  // down, as of a slide in over an edge

    private float x, y;
    private boolean may, told;

    void down(float atX, float atY) {
        x = atX; y = atY; told = false;
        may = atX >= LEFT && atX <= 1 && atY >= 0 && atY <= HEIGHT;
    }

    /** Whether the pull begins with this move: true once. */
    boolean move(float atX, float atY) {
        if (!may || told) return false;
        float in = atY - y;
        told = in > TRAVEL && in >= Math.abs(atX - x);
        return told;
    }

    /** Whether the finger that lifts (or is taken away, or joined by another) had begun one. */
    boolean end() {
        boolean was = told;
        may = told = false;
        return was;
    }
}
