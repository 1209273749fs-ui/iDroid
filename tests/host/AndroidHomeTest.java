// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** Host JVM unit test for which Home Screen Android's Home key shows (AndroidHomeState). */
public final class AndroidHomeTest {
    private static void check(boolean want, int usedBoot, int boot, long sincePaused, int tries, String what) {
        if (AndroidHomeState.toIos(usedBoot, boot, sincePaused, tries) != want) throw new AssertionError(what);
    }

    private static void bounce(boolean want, long sinceLeft, int bounces, String what) {
        if (AndroidHomeState.bounced(sinceLeft, bounces) != want) throw new AssertionError(what);
    }

    public static void main(String[] args) {
        check(true, 7, 7, -1, 0, "iOS was last in use");
        check(true, 7, 7, 60_000, 1, "an app since, and one start that did not stay");
        check(false, -1, 7, -1, 0, "the phone's own was last in use");
        check(false, 6, 7, -1, 0, "the phone was restarted");
        check(false, 7, 7, 40, 0, "Home over iOS goes back to Android");
        check(false, 7, 7, 60_000, 2, "iOS did not stay twice");
        bounce(false, -1, 0, "never left");
        bounce(true, 300, 0, "the phone's Home app gave up at once");
        bounce(true, 900, 1, "and once more");
        bounce(false, 900, 4, "not for ever");
        bounce(false, 5_000, 0, "the user came back");
        if (!AndroidHomeState.staysDefault("com.miui.home")) throw new AssertionError("HyperOS's stays the default");
        if (AndroidHomeState.staysDefault("com.google.android.apps.nexuslauncher") || AndroidHomeState.staysDefault(null))
            throw new AssertionError("another's need not");
        System.out.println("AndroidHomeTest: ok");
    }
}
