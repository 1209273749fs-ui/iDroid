// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.content.Context;
import android.os.FileObserver;
import android.util.Log;

import java.io.File;

/** The iOS UI publishes a complete file after confirmation and follows its UUID in install-jobs. */
final class GuestShare {
    private static final String HOME = "home-";
    private final Context app;
    private final InstallJobs store;
    private final Runnable home;
    private FileObserver observer;

    /** `leave` answers the icon in iOS that goes back to Android (guest/home). */
    GuestShare(Context context, File home, Runnable leave) {
        app = context.getApplicationContext();
        store = new InstallJobs(home);
        this.home = leave;
    }

    @SuppressWarnings("deprecation")
    synchronized void start() {
        if (observer != null) return;
        File dir = store.shares;
        if (!dir.isDirectory() && !dir.mkdirs()) {
            Log.e("iDroid", "Cannot create guest share directory");
            return;
        }
        observer = new FileObserver(dir.getPath(), FileObserver.MOVED_TO) {
            @Override public void onEvent(int event, String path) {
                if (path == null) return;
                if (path.startsWith(HOME)) {
                    if (new File(dir, path).delete()) home.run();
                } else claim(path);
            }
        };
        observer.startWatching();
        for (File folder : new File[]{store.pendingShares, dir}) {
            String[] pending = folder.list();
            if (pending != null) for (String key : pending) {
                // Asked for when nothing answered: too late now.
                if (key.startsWith(HOME)) new File(folder, key).delete();
                else claim(key);
            }
        }
    }

    synchronized void stop() {
        if (observer != null) observer.stopWatching();
        observer = null;
    }

    private synchronized void claim(String key) {
        if (observer != null && key.startsWith("install-")) Installer.shared(app, store, key);
    }
}
