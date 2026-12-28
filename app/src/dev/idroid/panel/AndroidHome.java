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
 * iOS as the phone's Home app, and the way back to the phone's own. HomeActivity, off until
 * Settings turns it on, is what Android starts; it shows nothing and starts one or the other
 * (AndroidHomeState).
 */
final class AndroidHome {
    private static final String BOOT = "boot", TRIES = "tries";
    /** When the panel was last paused, of elapsedRealtime; -1 while it is in front, or not yet. */
    private static volatile long paused = -1;

    private AndroidHome() {}

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("android-home", Context.MODE_PRIVATE);
    }

    private static ComponentName self(Context c) {
        return new ComponentName(c, HomeActivity.class);
    }

    static boolean enabled(Context c) {
        return c.getPackageManager().getComponentEnabledSetting(self(c))
                == PackageManager.COMPONENT_ENABLED_STATE_ENABLED;
    }

    static void enable(Context c, boolean on) {
        c.getPackageManager().setComponentEnabledSetting(self(c),
                on ? PackageManager.COMPONENT_ENABLED_STATE_ENABLED : PackageManager.COMPONENT_ENABLED_STATE_DEFAULT,
                PackageManager.DONT_KILL_APP);
        prefs(c).edit().clear().apply();
    }

    private static Intent home() {
        return new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME);
    }

    /** Whether Android's Home key comes to HomeActivity. */
    static boolean chosen(Context c) {
        ResolveInfo now = c.getPackageManager().resolveActivity(home(), PackageManager.MATCH_DEFAULT_ONLY);
        return now != null && now.activityInfo != null && c.getPackageName().equals(now.activityInfo.packageName);
    }

    static void choose(Context c) {
        try {
            c.startActivity(new Intent(Settings.ACTION_HOME_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (RuntimeException e) {
            Log.w("iDroid", "no Home settings", e);
        }
    }

    private static int boot(Context c) {
        return Settings.Global.getInt(c.getContentResolver(), Settings.Global.BOOT_COUNT, 0);
    }

    /** iOS's panel came to the front. */
    static void entered(Context c) {
        paused = -1;
        if (enabled(c)) prefs(c).edit().putInt(BOOT, boot(c)).apply();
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

    /** Shows the phone's own Home Screen, which Home keeps showing until iOS is entered again. */
    static boolean leave(Context c) {
        ComponentName own = own(c);
        if (own == null) return false;
        prefs(c).edit().remove(BOOT).remove(TRIES).apply();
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
