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
    private static ApplicationExitInfo last(Context c) { return last(c, 0); }

    /** `pid`: that process's end alone, 0 for any. */
    private static ApplicationExitInfo last(Context c, int pid) {
        if (Build.VERSION.SDK_INT < 30) return null;
        try {
            List<ApplicationExitInfo> all = c.getSystemService(ActivityManager.class)
                    .getHistoricalProcessExitReasons(c.getPackageName(), pid, 8);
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

    private static final String OWNER = "ikernel.app";
    private static final long EXIT_TOLD_MS = 1000;

    /** This process of the app is the one that has the running system now. */
    static void owns(File home) {
        try {
            java.nio.file.Path made = new File(home, OWNER + ".new").toPath();
            Files.write(made, (android.os.Process.myPid() + "\n" + BootRecord.recordedHost(home) + "\n")
                    .getBytes(StandardCharsets.UTF_8));
            Files.move(made, new File(home, OWNER).toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING,
                    java.nio.file.StandardCopyOption.ATOMIC_MOVE);
        } catch (IOException e) {
            Log.w("iDroid", "cannot write " + OWNER, e);
        }
    }

    /**
     * Whether the process of the app that last had the running system was force-stopped, by the user
     * or for them. Its end alone counts, for an older one was of another system. Android writes the
     * end down a moment after it, and an iDroid that is opened again at once waits for that.
     */
    static boolean forceStopped(Context c) {
        if (Build.VERSION.SDK_INT < 30) return false;
        int owner;
        try {
            File f = new File(Kernel.home(c), OWNER);
            List<String> lines = Files.readAllLines(f.toPath(), StandardCharsets.UTF_8);
            // Of the system that runs, each boot of which has a socket of its own: a record that could
            // not be replaced says nothing.
            String host = BootRecord.recordedHost(Kernel.home(c));
            if (lines.size() < 2 || host.isEmpty() || !host.equals(lines.get(1))) return false;
            owner = Integer.parseInt(lines.get(0));
            if (owner <= 0 || owner == android.os.Process.myPid()) return false;
            long since = f.lastModified();
            long deadline = SystemClock.uptimeMillis() + EXIT_TOLD_MS;
            while (true) {
                ApplicationExitInfo i = last(c, owner);
                // (Not that of an earlier process with the same number.)
                if (i != null && i.getTimestamp() >= since)
                    return forceStop(i.getReason(), i.getDescription(), c.getPackageName());
                if (SystemClock.uptimeMillis() >= deadline) return false;
                SystemClock.sleep(20);
            }
        } catch (IOException | NumberFormatException e) {
            return false;
        }
    }

    /**
     * Where the module is ending iOS, waits until it is done or has seen that iDroid is here again.
     * It writes the file first and looks for iDroid then, so one of the two always sees the other.
     */
    static void awaitModule(File home) {
        if (android.os.Looper.myLooper() == android.os.Looper.getMainLooper()) return;
        File f = new File(home, "ios.ending");
        long deadline = SystemClock.uptimeMillis() + 6000;  // one that was killed leaves the file
        while (f.exists() && Math.abs(System.currentTimeMillis() - f.lastModified()) < 6000
                && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(20);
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
