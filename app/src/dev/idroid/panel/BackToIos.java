// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.util.Log;
import android.window.BackEvent;

import java.util.function.BooleanSupplier;

/**
 * Android's back gesture, as it happens, given to the iOS of a panel (MainActivity.followBackGestures
 * says how; TianmenBridge has the same for a window of another app). Positions are the panel's own,
 * NaN for a gesture that says nothing of its finger.
 */
final class BackToIos {
    private final PanelView panel;
    private final boolean duo, ios, takes;
    private final BooleanSupplier rightIsBack;
    private boolean following;    // a gesture under way, which iOS takes
    private boolean fromEdge;     // a gesture from an edge owned by iOS (taken or not)
    private boolean homeGesture;  // right-edge swipe mapped to iOS's bottom-edge Home swipe
    private boolean mirrored;     // the Duo's right edge: back, as from the left one
    private boolean whole;        // told without a finger, on the Duo: a whole swipe at its end

    /** takes: whether the panel's system has edges at all. rightIsBack: MainActivity.rightEdgeForwardsToIos. */
    BackToIos(PanelView panel, Device device, boolean takes, BooleanSupplier rightIsBack) {
        this.panel = panel;
        this.duo = device == Device.DUO;
        this.ios = device.ios();
        this.takes = takes;
        this.rightIsBack = rightIsBack;
    }

    private float across(float x) { return mirrored ? panel.getWidth() - x : x; }

    void start(int edge, float x, float y, float progress) {
        whole = duo && Float.isNaN(x);
        Log.i("iDroidBack", "back: edge " + edge + " at " + x + ", " + y);
        if (whole) {
            following = homeGesture = mirrored = false;
            fromEdge = true;
            return;
        }
        boolean right = edge == BackEvent.EDGE_RIGHT;
        boolean rightForIos = right && rightIsBack.getAsBoolean();
        boolean rightForHome = right && !rightForIos && ios;
        fromEdge = takes && (edge == BackEvent.EDGE_LEFT || rightForIos || rightForHome);
        homeGesture = rightForHome;
        mirrored = rightForIos && duo;
        if (homeGesture) following = panel.homeStart(x, progress);
        else following = fromEdge && panel.backStart(across(x), y, rightForIos && !mirrored);
    }

    void move(float x, float y, float progress) {
        if (!following) return;
        if (homeGesture) panel.homeMove(x, progress);
        else panel.backMove(across(x), y);
    }

    void cancel() {
        if (following) panel.backEnd(false);
        following = fromEdge = homeGesture = whole = false;
    }

    /** The gesture is done, or a key was pressed. False where it is not iOS's, and the window's to answer. */
    boolean invoke() {
        boolean wasFollowing = following, wasFromEdge = fromEdge;
        // With no start told at all it is a key too.
        boolean wasWhole = whole || !wasFromEdge && duo;
        following = fromEdge = homeGesture = whole = false;
        Log.i("iDroidBack", "back: done, " + (wasFollowing ? "followed" : wasWhole ? "whole" : "not followed"));
        if (wasFollowing) panel.backEnd(true);
        else if (wasWhole && panel.showsIos()) panel.backWhole();
        // An edge swipe meant for iOS that iOS did not take is no Home either.
        else return wasFromEdge && panel.showsIos();
        return true;
    }
}
