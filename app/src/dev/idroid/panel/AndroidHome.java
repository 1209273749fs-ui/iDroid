// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ActivityInfo;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.os.SystemClock;
import android.provider.Settings;
import android.util.Log;

/**
 * iOS as the phone's Home app, and the way back to the phone's own. HomeActivity is what Android
 * starts; it shows nothing and starts one or the other (AndroidHomeState).
 *
 * The phone's own Home app has to be the default one while it is in use: HyperOS's ends itself
 * at its start when another is ("desired home has started, only kill self"), Android starts the
 * default again, and the two go round. So HomeActivity is on only while iOS is the Home Screen in
 * use. With it off Android itself returns the role to the system's Home app, which needs no
 * privilege; getting the role back does (Shizuku or root), or the user's choice in Settings.
 */
final class AndroidHome {
    private static final String BOOT = "boot", TRIES = "tries", WANTED = "wanted", ICON = "icon";
    /** Android moves the role a moment after HomeActivity is off; HomeActivity must not wait longer. */
    private static final long ROLE_MS = 2000;
    /**
     * HyperOS's Home app ends itself, to start afresh, once it hears that it is the default one
     * again (40 ms after the role moved, its process back 40 ms later). One shown before that
     * dies on the screen, and uncovers the panel.
     */
    private static final long SETTLE_MS = 400;
    private static final long COMMAND_MS = 5000;
    private static final java.util.concurrent.atomic.AtomicBoolean asking =
            new java.util.concurrent.atomic.AtomicBoolean();
    /** When the panel was last paused, of elapsedRealtime; -1 while it is in front, or not yet. */
    private static volatile long paused = -1;
    /** When the panel was last left for the phone's own Home Screen, or -1, and its returns since. */
    private static long left = -1;
    private static int bounces;

    private AndroidHome() {}

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("android-home", Context.MODE_PRIVATE);
    }

    private static ComponentName self(Context c) {
        return new ComponentName(c, HomeActivity.class);
    }

    /** Whether the user wants iOS as the Home Screen, in use at the moment or not. */
    static boolean enabled(Context c) {
        // Turned on by a version that kept no such key: the component was the switch.
        return prefs(c).getBoolean(WANTED, c.getPackageManager().getComponentEnabledSetting(self(c))
                == PackageManager.COMPONENT_ENABLED_STATE_ENABLED);
    }

    private static void component(Context c, boolean on) {
        PackageManager pm = c.getPackageManager();
        int want = on ? PackageManager.COMPONENT_ENABLED_STATE_ENABLED
                : PackageManager.COMPONENT_ENABLED_STATE_DEFAULT;
        if (pm.getComponentEnabledSetting(self(c)) != want)
            pm.setComponentEnabledSetting(self(c), want, PackageManager.DONT_KILL_APP);
    }

    /** Whether the phone's own Home app stays the default one (AndroidHomeState.staysDefault). */
    static boolean staysDefault(Context c) {
        ComponentName own = own(c);
        return own != null && AndroidHomeState.staysDefault(own.getPackageName());
    }

    /** Whether iOS's icon is to be brought up to date: once for each version of the app. */
    static boolean iconDue(Context c) {
        if (!enabled(c)) return false;
        long version;
        try {
            version = c.getPackageManager().getPackageInfo(c.getPackageName(), 0).lastUpdateTime;
        } catch (PackageManager.NameNotFoundException e) {
            return false;
        }
        if (prefs(c).getLong(ICON, 0) == version) return false;
        prefs(c).edit().putLong(ICON, version).apply();
        return true;
    }

    static void enable(Context c, boolean on) {
        SharedPreferences.Editor e = prefs(c).edit().clear();
        // In use from now on: Android starts HomeActivity as soon as the user has chosen it.
        if (on) e.putBoolean(WANTED, true).putInt(BOOT, boot(c));
        e.commit();
        component(c, on && !staysDefault(c));
    }

    private static Intent home() {
        return new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME);
    }

    /** Whether Android's Home key comes to HomeActivity. */
    static boolean chosen(Context c) {
        ResolveInfo now = c.getPackageManager().resolveActivity(home(), PackageManager.MATCH_DEFAULT_ONLY);
        return now != null && now.activityInfo != null && c.getPackageName().equals(now.activityInfo.packageName);
    }

    /** The role moves later than what the Home intent resolves to. */
    private static boolean holdsRole(Context c) {
        android.app.role.RoleManager roles = android.os.Build.VERSION.SDK_INT < 29 ? null
                : c.getSystemService(android.app.role.RoleManager.class);
        return roles != null && roles.isRoleHeld(android.app.role.RoleManager.ROLE_HOME);
    }

    static void choose(Context c) {
        if (enabled(c)) component(c, true);
        try {
            c.startActivity(new Intent(Settings.ACTION_HOME_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (RuntimeException e) {
            Log.w("iDroid", "no Home settings", e);
        }
    }

    private static int boot(Context c) {
        return Settings.Global.getInt(c.getContentResolver(), Settings.Global.BOOT_COUNT, 0);
    }

    /**
     * iOS's panel came to the front: it is the Home Screen in use, so Home comes back to it.
     * True where it is to be left again: the phone's Home app ended itself as the role moved to
     * it, which uncovered the panel. To take the role back here would keep it so.
     */
    static boolean entered(Context c) {
        paused = -1;
        if (!enabled(c)) return false;
        if (staysDefault(c)) {
            // An earlier version took the role: give it back, once.
            prefs(c).edit().putBoolean(WANTED, true).apply();
            ComponentName own = own(c);
            boolean had = chosen(c) || holdsRole(c);
            component(c, false);
            if (had && own != null) giveRole(c.getApplicationContext(), own);
            return false;
        }
        if (AndroidHomeState.bounced(left < 0 ? -1 : SystemClock.elapsedRealtime() - left, bounces)) {
            ++bounces;
            Log.w("iDroid", "back in iOS by itself (" + bounces + "): Home key " + chosen(c) + ", role " + holdsRole(c));
            ComponentName own = own(c);
            if (own != null && (chosen(c) || holdsRole(c))) giveRole(c.getApplicationContext(), own);
            return true;
        }
        left = -1;
        bounces = 0;
        prefs(c).edit().putBoolean(WANTED, true).putInt(BOOT, boot(c)).apply();
        component(c, true);
        Context app = c.getApplicationContext();
        if (chosen(app) || !asking.compareAndSet(false, true)) return false;
        new Thread(() -> {
            try {
                String user = Integer.toString(HostPrivilege.currentUserId());
                // Left again meanwhile: the role stays where it is.
                if (paused >= 0) return;
                if (!HostPrivilege.run(COMMAND_MS, "cmd", "role", "add-role-holder", "--user", user,
                        "android.app.role.HOME", app.getPackageName()) || !chosen(app))
                    HostPrivilege.run(COMMAND_MS, "cmd", "package", "set-home-activity", "--user", user,
                            self(app).flattenToShortString());
                Log.i("iDroid", "Android's Home key: " + (chosen(app) ? "iOS" : "still the phone's own"));
            } finally {
                asking.set(false);
            }
        }, "android-home").start();
        return false;
    }

    /** Gives the role to the phone's own Home app, if there is the privilege. */
    private static void giveRole(Context app, ComponentName own) {
        new Thread(() -> HostPrivilege.run(COMMAND_MS, "cmd", "role", "add-role-holder", "--user",
                Integer.toString(HostPrivilege.currentUserId()), "android.app.role.HOME", own.getPackageName()),
                "android-home-back").start();
    }

    static void paused() {
        paused = SystemClock.elapsedRealtime();
    }

    /** The panel came to the front and left it in order: it did not end in its start. */
    static void stayed(Context c) {
        if (prefs(c).getInt(TRIES, 0) != 0) prefs(c).edit().putInt(TRIES, 0).apply();
    }

    /** What the Home key does. */
    static void pressed(Context c) {
        SharedPreferences p = prefs(c);
        int tries = p.getInt(TRIES, 0);
        long since = paused < 0 ? -1 : SystemClock.elapsedRealtime() - paused;
        Device device = Device.current(c);
        boolean ready = device.ios() && device.installed(c);
        if (ready && AndroidHomeState.toIos(p.getInt(BOOT, -1), boot(c), since, tries)) {
            p.edit().putInt(TRIES, tries + 1).commit();  // before a start that may end the process
            c.startActivity(new Intent(c, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            return;
        }
        if (!leave(c)) choose(c);
    }

    /** Shows the phone's own Home Screen, which is the default one until iOS is entered again. */
    static boolean leave(Context c) {
        ComponentName own = own(c);
        if (own == null) return false;
        prefs(c).edit().remove(BOOT).remove(TRIES).apply();
        boolean was = chosen(c) || holdsRole(c);
        component(c, false);
        // Android moves the role by itself a second later.
        if (was) giveRole(c.getApplicationContext(), own);
        // On the caller's thread: only while it is in front may the app start another's activity.
        long until = SystemClock.elapsedRealtime() + ROLE_MS;
        while ((chosen(c) || holdsRole(c)) && SystemClock.elapsedRealtime() < until) SystemClock.sleep(20);
        if (chosen(c) || holdsRole(c)) Log.w("iDroid", "still Android's Home app after " + ROLE_MS + " ms");
        if (was) SystemClock.sleep(SETTLE_MS);
        left = SystemClock.elapsedRealtime();
        try {
            // Not the user leaving, to the panel: no picture-in-picture.
            c.startActivity(home().setComponent(own)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_USER_ACTION));
            return true;
        } catch (RuntimeException e) {
            Log.w("iDroid", "cannot start " + own, e);
            return false;
        }
    }

    /** The phone's own Home app: of the system's, the one of the highest priority. */
    private static ComponentName own(Context c) {
        ActivityInfo best = null;
        int priority = Integer.MIN_VALUE;
        for (ResolveInfo found : c.getPackageManager().queryIntentActivities(home(), 0)) {
            ActivityInfo a = found.activityInfo;
            if (a == null || c.getPackageName().equals(a.packageName)
                    || (a.applicationInfo.flags & ApplicationInfo.FLAG_SYSTEM) == 0) continue;
            // Settings' fallback, for a phone not unlocked yet, has a negative one.
            if (found.priority > priority && found.priority >= 0) {
                best = a;
                priority = found.priority;
            }
        }
        return best == null ? null : new ComponentName(best.packageName, best.name);
    }
}
