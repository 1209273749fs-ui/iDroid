// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** Optional Network.framework snapshot, then en0, DNS lookup and HTTPS. */
final class NetworkReport {
    static boolean complete(byte[] codes, int n) {
        if (n == 0) return false;
        if (codes[0] == 'B') return true;
        int start = pathCode((char) codes[0]) ? 1 : 0;
        return n - start >= 3 || (n - start == 2 && (codes[start + 1] == '-' || codes[start + 1] == 'T'));
    }

    private static boolean pathCode(char c) {
        return "ynotu".indexOf(c) >= 0;
    }

    static char path(String codes) {
        return !codes.isEmpty() && pathCode(codes.charAt(0)) ? codes.charAt(0) : '?';
    }

    // After the deadline only the unfinished stage timed out. Never infer a pass from Android.
    static String stages(String codes) {
        if (path(codes) != '?') codes = codes.substring(1);
        if (!codes.matches("[+-](?:[-T]|[+D][+HTS-]?)?")) return null;
        if (codes.length() == 1) return codes + "T?";
        boolean lookupFailed = codes.charAt(1) == 'D';
        if (codes.length() == 2) codes += lookupFailed || codes.charAt(1) == '+' ? "T" : "?";
        return codes.replace('D', '-');
    }
}
