// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

/** A finger in the rim band: a swipe comes down at the edge, a tap or a press where it is (#2525). */
public final class RimTouchTest extends RimTouch {
    private boolean waiting;
    private String events = "";

    @Override void down(int finger, long nanos, float x, float y) {
        events += "d" + finger + "@" + nanos + ":" + (int) x + "," + (int) y + " ";
    }

    @Override void delay(boolean start) {
        if (start) {
            if (waiting) throw new AssertionError("timer started twice");
            waiting = true;
        } else {
            waiting = false;
        }
    }

    /** A finger lifts, as PanelView has it: the held touch-down first, then its UP. */
    private void lift(int finger) {
        up(finger);
        events += "u" + finger + " ";
    }

    private void timeout() {
        if (!waiting) throw new AssertionError("no timer");
        waiting = false;
        run();
    }

    private void expect(String expected, boolean timer) {
        if (!events.equals(expected) || waiting != timer)
            throw new AssertionError("expected '" + expected + "' timer=" + timer
                    + ", got '" + events + "' timer=" + waiting);
        events = "";
    }

    private void test() {
        begin(0, 501, 360, 938, 1000, 24, true);
        if (!finishSwipe(0, 365, 691)) throw new AssertionError("a bottom flick needs no MOVE");
        expect("d0@501:360,1000 ", false);
        up(0);
        begin(0, 502, 360, 938, 1000, 24, true);
        if (finishSwipe(0, 420, 936)) throw new AssertionError("horizontal scroll");
        lift(0);
        expect("d0@502:360,938 u0 ", false);
        begin(0, 503, 360, 938, 1000, 24, true);
        if (!cancel(0) || finishSwipe(0, 360, 500)) throw new AssertionError("cancelled");
        expect("", false);
        // Away from the rims: down at once, every sample sent.
        begin(0, 1, 500, 1500, 1500, 24, true);
        expect("d0@1:500,1500 ", false);
        if (!move(0, 600, 1600)) throw new AssertionError("a finger not held moves");
        up(0);
        expect("", false);

        // A tap on a button at the top (the edit mode's Done): where the finger was.
        begin(0, 10, 900, 60, 0, 24, true);
        expect("", true);
        if (move(0, 905, 70)) throw new AssertionError("a finger within the slop is still held");
        up(0);
        expect("d0@10:900,60 ", false);

        // A swipe down from the top (Notification Center): down at the edge, at its own time.
        begin(0, 20, 300, 50, 0, 24, true);
        if (move(0, 300, 60)) throw new AssertionError("within the slop");
        expect("", true);
        if (!move(0, 300, 120)) throw new AssertionError("past the slop the sample goes on");
        expect("d0@20:300,0 ", false);
        if (!move(0, 300, 400)) throw new AssertionError("a swipe under way moves");
        up(0);
        expect("", false);

        // A swipe Home from the bottom.
        begin(1, 30, 540, 3060, 3120, 24, true);
        if (!move(1, 540, 2900)) throw new AssertionError("past the slop");
        expect("d1@30:540,3120 ", false);

        // Held still: a press where it is once the timer runs out; nothing more after.
        begin(0, 40, 100, 40, 0, 24, true);
        timeout();
        expect("d0@40:100,40 ", false);
        if (!move(0, 100, 300)) throw new AssertionError("released fingers move");
        up(0);
        expect("", false);

        // Cancelled while held: iOS never saw it.
        begin(0, 50, 100, 40, 0, 24, true);
        if (!cancel(0)) throw new AssertionError("a held finger's cancel is ours");
        expect("", false);
        begin(0, 51, 500, 1500, 1500, 24, true);
        if (cancel(0)) throw new AssertionError("a finger iOS has is cancelled there");
        expect("d0@51:500,1500 ", false);

        // A second finger away from the rims: the held one lands where it is first.
        begin(0, 60, 100, 40, 0, 24, true);
        begin(1, 61, 700, 1500, 1500, 24, false);
        expect("d0@60:100,40 d1@61:700,1500 ", false);

        // A second finger in the band is not held: with two down, none is a swipe over an edge.
        begin(0, 70, 100, 40, 0, 24, true);
        begin(1, 71, 700, 30, 0, 24, false);
        expect("d0@70:100,40 d1@71:700,30 ", false);

        // A tap with two fingers, the second in the band and the first lifted first: iOS has
        // both down before either lifts, as PanelView sends them (up() before a finger's UP).
        begin(0, 72, 500, 1500, 1500, 24, true);
        begin(1, 73, 700, 30, 0, 24, false);
        lift(0);
        lift(1);
        expect("d0@72:500,1500 d1@73:700,30 u0 u1 ", false);

        // The connection goes while a finger is held, and its slot is another finger's on the
        // next: iOS hears of the new one only.
        begin(0, 74, 100, 40, 0, 24, true);
        reset();
        expect("", false);
        begin(0, 75, 500, 1500, 1500, 24, true);
        expect("d0@75:500,1500 ", false);
        begin(0, 76, 100, 40, 0, 24, true);
        reset();
        begin(0, 77, 300, 50, 0, 24, true);
        lift(0);
        expect("d0@77:300,50 u0 ", false);

        // A touch-down sent late says when the finger came down, which ikernel believes of
        // one up to 250 ms old (mach_time_of): the wait leaves the way to iOS 100 ms of that.
        if (HOLD_MS > 150) throw new AssertionError("a held finger's time would be too old: " + HOLD_MS);

        // Samples of other fingers pass while one is held.
        begin(2, 80, 100, 40, 0, 24, true);
        if (!move(0, 1, 1)) throw new AssertionError("another finger's sample");
        up(0);
        expect("", true);
        up(2);
        expect("d2@80:100,40 ", false);

        // Left-edge inward horizontal swipe snaps down to screen.left (0).
        begin(0, 90, 55, 836, 0, 836, 24, true);
        expect("", true);
        if (move(0, 65, 836)) throw new AssertionError("within slop on left edge");
        if (!move(0, 110, 840)) throw new AssertionError("past slop inward on left edge");
        expect("d0@90:0,836 ", false);

        // Left-edge vertical scroll stays at original x (does not hijack into back swipe).
        begin(0, 91, 55, 836, 0, 836, 24, true);
        if (!move(0, 60, 750)) throw new AssertionError("past slop vertically near left edge");
        expect("d0@91:55,836 ", false);

        // Left-edge tap lands at original x.
        begin(0, 92, 55, 836, 0, 836, 24, true);
        lift(0);
        expect("d0@92:55,836 u0 ", false);

        // Top-left corner: horizontal inward swipe snaps x, vertical downward swipe snaps y.
        begin(0, 93, 45, 45, 0, 0, 24, true);
        if (!move(0, 110, 50)) throw new AssertionError("corner horizontal swipe");
        expect("d0@93:0,45 ", false);
        begin(0, 94, 45, 45, 0, 0, 24, true);
        if (!move(0, 50, 110)) throw new AssertionError("corner vertical swipe");
        expect("d0@94:45,0 ", false);
    }

    public static void main(String[] args) {
        new RimTouchTest().test();
        System.out.println("RimTouchTest: ok");
    }
}
