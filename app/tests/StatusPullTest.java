// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

public final class StatusPullTest {
    private static int failed;
    private static void check(String what, boolean ok) {
        if (!ok) { failed++; System.out.println("FAIL " + what); }
    }
    private static boolean[] run(float... p) {
        StatusPull s = new StatusPull();
        boolean began = false;
        s.down(p[0], p[1]);
        for (int i = 2; i < p.length; i += 2) began |= s.move(p[i], p[i + 1]);
        return new boolean[]{began, s.end()};
    }
    public static void main(String[] a) {
        boolean[] r = run(.93f, .066f, .93f, .07f, .93f, .1f);
        check("a pull from the icons", r[0] && r[1]);
        StatusPull s = new StatusPull();
        s.down(.93f, .066f);
        check("said once", s.move(.93f, .1f) && !s.move(.93f, .2f) && s.end() && !s.end());
        check("the next finger starts anew", !s.move(.93f, .5f));
        r = run(.93f, .066f, .935f, .07f);
        check("a tap is none", !r[0] && !r[1]);
        check("sideways is none", !run(.93f, .05f, .8f, .1f)[0]);
        check("up is none", !run(.93f, .07f, .93f, .01f)[0]);
        check("from the content is none", !run(.93f, .2f, .93f, .6f)[0]);
        check("from the left is none", !run(.3f, .05f, .3f, .4f)[0]);
        check("not a number is none", !run(Float.NaN, Float.NaN, .9f, .9f)[0]);
        System.out.println(failed == 0 ? "StatusPullTest PASS" : failed + " failed");
        if (failed != 0) System.exit(1);
    }
}
