// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.os.Build;
import android.os.SystemClock;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardOpenOption;
import java.util.List;

/**
 * Why iOS started, was gone on with or ended, and how long the user waited: one line each in the
 * device's home, kept over boots, which ikernel.log is not. It says how often the app's process is
 * ended under a running iOS, which nothing else told.
 */
final class SessionLog {
    static final String NAME = "session.log";
    private static final int MOST_BYTES = 64 * 1024;

    private SessionLog() { }

    static synchronized void add(Context c, String event, String detail) {
        File f = new File(Kernel.home(c), NAME);
        String line = java.time.LocalDateTime.now().truncatedTo(java.time.temporal.ChronoUnit.SECONDS)
                + "\tapp " + android.os.Process.myPid() + "\t" + event + (detail.isEmpty() ? "" : "\t" + detail) + "\n";
        try {
            if (f.length() > MOST_BYTES)
                Files.write(f.toPath(), lastHalf(Files.readAllBytes(f.toPath())));
            Files.write(f.toPath(), line.getBytes(StandardCharsets.UTF_8), StandardOpenOption.CREATE, StandardOpenOption.APPEND);
        } catch (IOException e) {
            Log.w("iDroid", "cannot write " + f, e);
        }
    }

    /** From the first whole line in the second half. */
    static byte[] lastHalf(byte[] all) {
        int from = all.length / 2;
        while (from < all.length && all[from - 1] != '\n') ++from;
        return java.util.Arrays.copyOfRange(all, from, all.length);
    }

    /** How the app's main process before this one ended, or null where Android does not say. */
    private static ApplicationExitInfo last(Context c) {
        if (Build.VERSION.SDK_INT < 30) return null;
        try {
            List<ApplicationExitInfo> all = c.getSystemService(ActivityManager.class)
                    .getHistoricalProcessExitReasons(c.getPackageName(), 0, 8);
            for (ApplicationExitInfo i : all)
                if (c.getPackageName().equals(i.getProcessName())) return i;  // not one like :watch
        } catch (RuntimeException e) {
            Log.w("iDroid", "cannot ask how the app ended", e);
        }
        return null;
    }

    static String lastExit(Context c) {
        ApplicationExitInfo i = last(c);
        if (i == null) return "";
        long ago = (System.currentTimeMillis() - i.getTimestamp()) / 1000;
        return "the app's last process " + i.getPid() + " ended " + ago + " s ago, reason " + i.getReason()
                + " (" + i.getDescription() + "), importance " + i.getImportance();
    }

    /** Whether the app's last process was force-stopped, by the user or for them. */
    static boolean forceStopped(Context c) {
        ApplicationExitInfo i = last(c);
        return i != null && forceStop(i.getReason(), i.getDescription(), c.getPackageName());
    }

    /** ("stop dev.idroid.panel due to from pid 123": a task swiped away has the same reason, another text.) */
    static boolean forceStop(int reason, String description, String app) {
        return reason == ApplicationExitInfo.REASON_USER_REQUESTED && description != null
                && description.startsWith("stop " + app);
    }

    private static volatile long awaited;  // since when the user waits for iOS's picture; 0: not

    static void waiting() { awaited = SystemClock.elapsedRealtime(); }

    /** iOS's picture is on the panel. Called for every look at the panel, and cheap but for the first. */
    static void shown(Context c) {
        long from = awaited;
        if (from == 0) return;
        awaited = 0;
        long took = SystemClock.elapsedRealtime() - from;
        Context app = c.getApplicationContext();
        new Thread(() -> add(app, "shown", took + " ms after coming to the front"), "session-log").start();
    }
}
