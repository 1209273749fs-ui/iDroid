// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

/**
 * What DuoOrientationLock does next, with nothing of Android's: for one start of iOS, told apart by
 * its stamp. `saved` is what a later app process needs: nothing was done yet, a lock may stand that
 * was set or is to be lifted here (`owed`), or it is over (`done`). A lock that is owed is lifted
 * whatever happened since, and only iOS's own "unlocked" after an unlock ends that. Without one
 * owed, a change that nobody here asked for is the user's, and ends it too.
 */
final class DuoLockSteps {
    enum Do { NOTHING, WAIT, LOCK, UNLOCK, LIFTED, WOULD_NOT_LOCK, GIVE_UP }

    static final int TRIES = 6;  // commands, of both kinds, before it rests until the app is opened again
    private static final int WAITS = 6;

    private final String stamp;
    private boolean done, owed, rests;
    private boolean sent, locks;  // a command is on its way; the last one was to lock
    private int tries, waited;
    private int told = -1;  // iOS's last word since its start: 0, 1, or none

    DuoLockSteps(long stamp, String saved) {
        this.stamp = Long.toString(stamp);
        done = saved.equals(this.stamp);
        owed = saved.equals(this.stamp + " owed");
    }

    /** What is kept for the next process; empty: nothing yet. */
    String saved() { return done ? stamp : owed ? stamp + " owed" : ""; }

    /** Whether a lock that iOS tells of may be the one set here. */
    boolean busy() { return (tries > 0 || owed) && !done && !rests; }
    boolean owes() { return owed && !done; }
    boolean waits() { return sent; }

    /** The app is in front again: what was given up is tried anew. */
    void resume() {
        sent = rests = false;
        tries = waited = 0;
    }

    /**
     * iOS's word, 0 or 1, since its start. True where that ended it. With Android's auto-rotate on
     * nothing ends it before the first command: a SpringBoard that starts may say both in turn.
     */
    boolean heard(int now, boolean autoRotate) {
        int before = told;
        told = now;
        if (sent || done || before < 0 || before == now) return false;
        if (owed ? now == 1 : autoRotate) return false;
        done = true;
        return true;
    }

    /** `says`: iOS's word, 0 or 1, and -1 where none came since the last command, or its start. */
    Do next(boolean autoRotate, int says) {
        if (done || rests) return Do.NOTHING;
        if (sent) {
            sent = false;
            if (!locks && says == 0) {
                done = true;
                return Do.LIFTED;
            }
            if (tries >= TRIES) {
                // It says that it is unlocked, and will not have it otherwise.
                if (locks && says == 0) {
                    done = true;
                    return Do.WOULD_NOT_LOCK;
                }
                rests = true;
                return Do.GIVE_UP;
            }
            // Unlocked only from a lock that iOS has told of; an unlock without an answer is asked again.
            return says == 1 || says < 0 && !locks ? Do.UNLOCK : Do.LOCK;
        }
        if (owed) return Do.UNLOCK;
        if (!autoRotate) return Do.NOTHING;
        if (says < 0 && waited++ < WAITS) return Do.WAIT;
        return says == 1 ? Do.UNLOCK : Do.LOCK;
    }

    /** Before the command goes, for saved() to be written first. */
    void owe() { owed = true; }

    void sent(boolean lock) {
        sent = true;
        locks = lock;
        ++tries;
    }
}
