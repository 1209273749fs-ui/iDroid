// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** Host JVM unit test for which Home Screen Android's Home key shows (AndroidHomeState). */
public final class AndroidHomeTest {
    private static void check(boolean want, int usedBoot, int boot, long sincePaused, int tries, String what) {
        if (AndroidHomeState.toIos(usedBoot, boot, sincePaused, tries) != want) throw new AssertionError(what);
    }

    public static void main(String[] args) {
        check(true, 7, 7, -1, 0, "iOS was last in use");
        check(true, 7, 7, 60_000, 1, "an app since, and one start that did not stay");
        check(false, -1, 7, -1, 0, "the phone's own was last in use");
        check(false, 6, 7, -1, 0, "the phone was restarted");
        check(false, 7, 7, 40, 0, "Home over iOS goes back to Android");
        check(false, 7, 7, 60_000, 2, "iOS did not stay twice");
        System.out.println("AndroidHomeTest: ok");
    }
}
