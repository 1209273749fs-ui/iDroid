// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

import android.content.Context;
import android.database.ContentObserver;
import android.net.Uri;
import android.os.FileObserver;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;

/**
 * iPhone Duo's orientation lock. iOS keeps one for each panel: the outer one's is the lock that
 * idroid-installd reads and sets, the inner one's is its own. OrientationLockSync is for devices
 * with one lock and holds the window upright with it, which a foldable's must never be. Here, with
 * Android's auto-rotate on, the outer panel's lock is lifted once for each start of iOS, told apart
 * by its Home Screen's stamp, which a new app process finds too: iOS keeps that lock over a
 * restart, and while it holds, the window turns with the phone and its picture does not. Set in iOS
 * after that it stays, and `locked` is told, so that the window stays upright on that panel.
 *
 * iOS's word alone is not enough for that. A SpringBoard that has just started can answer
 * "unlocked" with the lock on (v2.2.5: Control Center showed it lit, and the picture stayed), and
 * idroid-installd passes on no command that the answer makes needless. So the lock is set first,
 * until iOS says that it is, and lifted then: what it says after that is so. A lock set here is on
 * paper before it is set, and lifted by whoever comes next (DuoLockSteps). What the user changes in
 * the second or two that takes cannot be told from an answer.
 */
final class DuoOrientationLock {
    private static final String TAG = "iDroid";
    private static final String FILE_NAME = "orientation-lock";  // OrientationLockSync's
    private static final String LIFTED_NAME = "orientation-lock.lifted";  // the stamp it was lifted for
    private static final long ANSWER_MS = 7000;  // idroid-installd gives its helper five seconds
    private static final long REPORT_MS = 1000;

    private final Context app;
    private final Runnable changed;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final Runnable next = this::lift;
    private final File said, lifted;
    private ContentObserver settings;
    private FileObserver guest;
    private long stamp;   // the system `steps` is of
    private DuoLockSteps steps = new DuoLockSteps(0, "0");
    private long sentAt;
    private boolean locked;

    /** `changed` is told on the main thread. All methods are the main thread's too. */
    DuoOrientationLock(Context context, Runnable changed) {
        app = context.getApplicationContext();
        this.changed = changed;
        said = new File(Device.DUO.home(app), FILE_NAME);
        lifted = new File(Device.DUO.home(app), LIFTED_NAME);
    }

    /** Whether iOS holds the outer panel's picture as it is. */
    boolean locked() { return locked && !steps.busy(); }

    @SuppressWarnings("deprecation")  // FileObserver(File, int) requires API 29
    void start() {
        if (settings != null) return;
        File dir = Device.DUO.home(app);
        dir.mkdirs();
        settings = new ContentObserver(main) {
            @Override public void onChange(boolean selfChange) { again(0); }
        };
        Uri uri = Settings.System.getUriFor(Settings.System.ACCELEROMETER_ROTATION);
        if (uri != null) app.getContentResolver().registerContentObserver(uri, false, settings);
        guest = new FileObserver(dir.getPath(), FileObserver.CLOSE_WRITE | FileObserver.MOVED_TO) {
            @Override public void onEvent(int event, String path) {
                if (FILE_NAME.equals(path)) main.post(DuoOrientationLock.this::guestSaid);
            }
        };
        guest.startWatching();
        look();
        steps.resume();
        guestSaid();
        again(0);
    }

    void stop() {
        if (settings != null) app.getContentResolver().unregisterContentObserver(settings);
        if (guest != null) guest.stopWatching();
        settings = null;
        guest = null;
        main.removeCallbacksAndMessages(null);
        // Not left on while nobody looks; the next start() asks whether it is so.
        if (steps.owes()) Installer.setOrientationLocked(app, Device.DUO, false);
        steps.resume();
    }

    /** iOS's Home Screen is up, and takes commands. */
    void onHomeReady() { again(0); }

    private void again(long delayMs) {
        if (settings == null || steps.waits()) return;  // (its answer's time comes first)
        main.removeCallbacks(next);
        main.postDelayed(next, delayMs);
    }

    /** Another start of iOS begins anew. */
    private void look() {
        long now = HomeReady.stamp(app);
        if (now == stamp) return;
        stamp = now;
        steps = new DuoLockSteps(now, now == 0 ? "0" : read(lifted));
    }

    private void lift() {
        if (settings == null) return;
        look();
        boolean answer = steps.waits();
        // What it was before is worth knowing: idroid-installd says it as the Home Screen comes.
        int says = said.lastModified() >= (answer ? sentAt : stamp) ? said() : -1;
        boolean first = !steps.owes();
        DuoLockSteps.Do what = steps.next(rotates(), says);
        switch (what) {
            case NOTHING: return;
            case WAIT: again(REPORT_MS); return;
            case LOCK: case UNLOCK: break;
            default:
                tell(what == DuoLockSteps.Do.LIFTED ? "lifted" : what == DuoLockSteps.Do.WOULD_NOT_LOCK
                        ? "would not lock" : says < 0 ? "no answer" : "still locked");
                write(steps.saved());
                changed.run();
                return;
        }
        boolean lock = what == DuoLockSteps.Do.LOCK;
        steps.owe();
        if (!write(steps.saved()) && lock) return;  // nobody would know whose lock it is
        long at = System.currentTimeMillis() - 20;  // a file's time is the last tick's
        if (!Installer.setOrientationLocked(app, Device.DUO, lock)) {  // no iOS takes it
            again(ANSWER_MS);
            return;
        }
        if (first) tell("before: " + (says < 0 ? "not told" : says == 1 ? "locked" : "unlocked"));
        steps.sent(lock);
        sentAt = at;
        main.postDelayed(next, ANSWER_MS);
    }

    private void tell(String what) {
        Log.i(TAG, "Duo's outer orientation lock: " + what);
        SessionLog.add(app, "outer-lock", what);
    }

    private void guestSaid() {
        look();
        if (steps.waits()) {  // the answer: what follows it need not wait its whole time
            main.removeCallbacks(next);
            main.postDelayed(next, 200);
        }
        int now = said();
        if (now < 0) return;  // nothing yet, or half of it
        if (stamp != 0 && said.lastModified() >= stamp && steps.heard(now, rotates())) {
            tell("changed in iOS: " + (now == 1 ? "locked" : "unlocked"));
            write(steps.saved());
        }
        if (now == 1 == locked) return;
        locked = !locked;
        Log.i(TAG, "Duo's outer orientation lock: iOS says " + (locked ? "locked" : "unlocked"));
        changed.run();
    }

    private boolean rotates() {
        return Settings.System.getInt(app.getContentResolver(), Settings.System.ACCELEROMETER_ROTATION, 0) != 0;
    }

    private int said() {
        String now = read(said);
        return now.equals("0") ? 0 : now.equals("1") ? 1 : -1;
    }

    private static String read(File f) {
        try {
            return new String(Files.readAllBytes(f.toPath())).trim();
        } catch (IOException e) {
            return "";
        }
    }

    private boolean write(String text) {
        try {
            Files.write(lifted.toPath(), text.getBytes());
            return true;
        } catch (IOException e) {
            Log.w(TAG, "Duo's outer orientation lock", e);
            return false;
        }
    }
}
