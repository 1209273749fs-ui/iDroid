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
     * Whether Home goes to iOS. `usedBoot`: the boot iOS was last entered in, -1 where the
     * phone's own Home Screen was used since; `sincePaused`: how long ago the panel in front
     * was paused, -1 where it was not in front; `tries`: its starts by Home since it last stayed.
     */
    static boolean toIos(int usedBoot, int boot, long sincePaused, int tries) {
        if (usedBoot < 0 || usedBoot != boot) return false;
        if (sincePaused >= 0 && sincePaused < IN_FRONT_MS) return false;
        return tries < TRIES;
    }
}
