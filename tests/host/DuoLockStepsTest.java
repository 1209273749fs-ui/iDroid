// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

import dev.idroid.panel.DuoLockSteps.Do;

/** DuoLockSteps against an iOS that answers, lies at first, says nothing, or is left half way. */
public final class DuoLockStepsTest {
    private static int checks;

    private static void is(Object got, Object want, String what) {
        if (!got.equals(want)) throw new AssertionError(what + ": " + got + ", not " + want);
        ++checks;
    }

    private static Do go(DuoLockSteps s, int says) {
        Do d = s.next(true, says);
        if (d == Do.LOCK || d == Do.UNLOCK) {
            s.owe();
            s.sent(d == Do.LOCK);
        }
        return d;
    }

    public static void main(String[] args) {
        // "Unlocked" may be a lie: locked first. A "locked" is not.
        DuoLockSteps s = new DuoLockSteps(7, "");
        is(go(s, 0), Do.LOCK, "no trust in unlocked");
        is(s.saved(), "7 owed", "on paper");
        is(go(s, 1), Do.UNLOCK, "lifted from a told lock");
        is(go(s, 0), Do.LIFTED, "lifted");
        is(s.saved(), "7", "over");
        is(go(s, 1), Do.NOTHING, "once a start");
        is(new DuoLockSteps(7, "7").next(true, 1), Do.NOTHING, "a new process finds it done");
        is(new DuoLockSteps(8, "7").next(true, 1), Do.UNLOCK, "a new iOS does not");
        is(new DuoLockSteps(8, "7 owed").owes(), false, "another iOS's debt");

        // Left or killed after the lock was set: whoever comes next lifts it, auto-rotate or not.
        s = new DuoLockSteps(7, "7 owed");
        is(s.busy(), true, "not taken for the user's");
        is(s.next(false, 1), Do.UNLOCK, "killed in between");
        s = new DuoLockSteps(7, "");
        go(s, 0);
        s.resume();
        is(s.next(false, -1), Do.UNLOCK, "left in between");

        // Lost answers, and giving up: nothing is over, and the next look at the app tries again.
        s = new DuoLockSteps(7, "");
        is(go(s, 1), Do.UNLOCK, "1");
        for (int i = 1; i < DuoLockSteps.TRIES; ++i) is(go(s, -1), Do.UNLOCK, "no answer");
        is(go(s, -1), Do.GIVE_UP, "gives up");
        is(s.saved(), "7 owed", "owed still");
        is(go(s, 1), Do.NOTHING, "rests");
        s.resume();
        is(go(s, 1), Do.UNLOCK, "tried again");
        is(go(s, 1), Do.UNLOCK, "still locked");
        is(go(s, 0), Do.LIFTED, "lifted at last");

        // An iOS that never locks is unlocked.
        s = new DuoLockSteps(7, "");
        for (int i = 0; i < DuoLockSteps.TRIES; ++i) is(go(s, 0), Do.LOCK, "asked to lock");
        is(go(s, 0), Do.WOULD_NOT_LOCK, "would not");

        // No word at all of what it was: waits a while.
        s = new DuoLockSteps(7, "");
        for (int i = 0; i < 6; ++i) is(s.next(true, -1), Do.WAIT, "waits");
        is(s.next(true, -1), Do.LOCK, "then begins");

        // The user's own lock while Android's auto-rotate is off is not lifted when that comes on.
        s = new DuoLockSteps(7, "");
        is(s.heard(0, false), false, "the first word");
        is(s.next(false, 0), Do.NOTHING, "auto-rotate is off");
        is(s.heard(1, false), true, "the user locks");
        is(s.next(true, 1), Do.NOTHING, "and keeps it");
        // With it on, a starting iOS that says both in turn is no user.
        s = new DuoLockSteps(7, "");
        s.heard(0, true);
        is(s.heard(1, true), false, "no user yet");
        is(s.next(true, 1), Do.UNLOCK, "lifted");
        System.out.println("duo lock steps: " + checks + " checks passed");
    }
}
