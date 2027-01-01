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
 * with one lock and holds the window upright with it, which a foldable's must never be. Here
 * Android's auto-rotate only lifts the outer panel's lock, as it is turned on and once iOS's
 * Home Screen is up: iOS keeps that lock over a restart, and while it holds, the window turns
 * with the phone and its picture does not. Where iOS's own switch then sets the lock, `locked`
 * is told, so that the window stays as it is on that panel.
 */
final class DuoOrientationLock {
    private static final String TAG = "iDroid";
    private static final String FILE_NAME = "orientation-lock";  // OrientationLockSync's

    private final Context app;
    private final Runnable changed;
    private final Handler main = new Handler(Looper.getMainLooper());
    private ContentObserver settings;
    private FileObserver guest;
    private boolean home;
    // The boot of iOS its lock was lifted in, with Android's auto-rotate on since: once, so that the
    // lock set in iOS itself stays as the app goes and comes, or its activity is made anew.
    private static int liftedBoot = -1;
    private volatile boolean locked;

    /** `changed` is told on the main thread. All methods are the main thread's too. */
    DuoOrientationLock(Context context, Runnable changed) {
        app = context.getApplicationContext();
        this.changed = changed;
    }

    /** Whether iOS holds the outer panel's picture as it is. */
    boolean locked() { return locked; }

    @SuppressWarnings("deprecation")  // FileObserver(File, int) requires API 29
    void start() {
        if (settings != null) return;
        File dir = Device.DUO.home(app);
        dir.mkdirs();
        settings = new ContentObserver(main) {
            @Override public void onChange(boolean selfChange) { androidChanged(); }
        };
        Uri uri = Settings.System.getUriFor(Settings.System.ACCELEROMETER_ROTATION);
        if (uri != null) app.getContentResolver().registerContentObserver(uri, false, settings);
        guest = new FileObserver(dir.getPath(), FileObserver.CLOSE_WRITE | FileObserver.MOVED_TO) {
            @Override public void onEvent(int event, String path) {
                if (FILE_NAME.equals(path)) main.post(DuoOrientationLock.this::guestSaid);
            }
        };
        guest.startWatching();
        guestSaid();
        androidChanged();
    }

    void stop() {
        if (settings != null) app.getContentResolver().unregisterContentObserver(settings);
        if (guest != null) guest.stopWatching();
        settings = null;
        guest = null;
    }

    /** iOS's Home Screen is up, and takes commands. */
    void onHomeReady() {
        home = true;
        androidChanged();
    }

    private void androidChanged() {
        boolean on = Settings.System.getInt(app.getContentResolver(), Settings.System.ACCELEROMETER_ROTATION, 0) != 0;
        int boot = Kernel.generation();
        if (!on) liftedBoot = -1;
        if (!on || !home || liftedBoot == boot) return;
        boolean sent = Installer.setOrientationLocked(app, Device.DUO, false);
        Log.i(TAG, "Duo's outer orientation lock: lifted, sent=" + sent);
        if (sent) liftedBoot = boot;
    }

    private void guestSaid() {
        boolean now = false;
        try {
            now = new String(Files.readAllBytes(new File(Device.DUO.home(app), FILE_NAME).toPath())).trim().equals("1");
        } catch (IOException e) { /* iOS has said nothing yet */ }
        if (now == locked) return;
        locked = now;
        Log.i(TAG, "Duo's outer orientation lock: iOS says " + (now ? "locked" : "unlocked"));
        changed.run();
    }
}
