// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/**
 * Which Home Screen Android's Home key is to show while iDroid is the Home app (AndroidHome):
 * the one last in use. A restart of the phone, or iOS's panel failing again and again, goes to
 * the phone's own.
 */
final class AndroidHomeState {
    /** Home pressed over iOS's panel pauses it just before HomeActivity starts. */
    static final long IN_FRONT_MS = 1000;
    /** Starts of the panel with none that stayed. */
    static final int TRIES = 2;

    private AndroidHomeState() {}

    /**
     * Whether the phone's own Home app `own` (its package) stays the default one while iOS is in
     * use. HyperOS's has to: with another the system puts away gesture navigation (**measured**,
     * navigation_mode 2 to 0 within 9 ms of the role's move) and the Home app ends itself, so each
     * way back to it was a move of the role, two seconds long, that the buttons could outlast.
     */
    static boolean staysDefault(String own) {
        return "com.miui.home".equals(own);
    }

    /**
     * Whether Home goes to iOS. `usedBoot`: the boot iOS was last entered in, -1 where the
     * phone's own Home Screen was used since; `sincePaused`: how long ago the panel in front
     * was paused, -1 where it was not in front; `tries`: its starts by Home since it last stayed.
     */
    static boolean toIos(int usedBoot, int boot, long sincePaused, int tries) {
        if (usedBoot < 0 || usedBoot != boot) return false;
        if (sincePaused >= 0 && sincePaused < IN_FRONT_MS) return false;
        return tries < TRIES;
    }

    /** How soon after it was left the panel is in front again when the phone's Home app gave up. */
    static final long BOUNCE_MS = 2500;
    static final int BOUNCES = 4;  // the panel may be made anew, and so counted twice, at each

    /**
     * Whether the panel came back of itself and is to be left again. `sinceLeft`: how long ago it
     * was left for the phone's own Home Screen, -1 where it was not; `bounces`: how often it has
     * come back since the user asked.
     */
    static boolean bounced(long sinceLeft, int bounces) {
        return sinceLeft >= 0 && sinceLeft < BOUNCE_MS && bounces < BOUNCES;
    }
}
