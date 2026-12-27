// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.nio.charset.StandardCharsets;
import java.util.Objects;

public final class NetworkReportTest {
    private static void check(String raw, boolean done, String expected) {
        byte[] bytes = raw.getBytes(StandardCharsets.US_ASCII);
        if (NetworkReport.complete(bytes, bytes.length) != done ||
                !Objects.equals(NetworkReport.stages(raw), expected)) throw new AssertionError(raw);
    }

    public static void main(String[] args) {
        check("", false, null);
        check("B", true, null);
        check("+", false, "+T?");
        check("++", false, "++T");
        check("+D", false, "+-T");
        check("+D+", true, "+-+");
        check("-D-", true, "---");
        check("+DS", true, "+-S");
        check("+DH", true, "+-H");
        check("+DT", true, "+-T");
        check("+DX", true, null);
        check("+-", true, "+-?");
        check("-T", true, "-T?");
        for (String result : new String[]{"+++", "-++", "++-", "++H", "++T", "++S"})
            check(result, true, result);
        for (String invalid : new String[]{"+-+", "+T+", "++X", "123"})
            check(invalid, true, null);
        check("y", false, null);
        check("y+", false, "+T?");
        check("y++", false, "++T");
        check("y+++", true, "+++");
        check("n+++", true, "+++");
        check("o-D", false, "--T");
        check("o-D-", true, "---");
        check("t+T", true, "+T?");
        check("u+DS", true, "+-S");
        check("y++X", true, null);
        check("yy++", true, null);
        if (NetworkReport.path("+++") != '?' || NetworkReport.path("") != '?') throw new AssertionError();
        for (char c : "ynotu".toCharArray())
            if (NetworkReport.path(c + "+++") != c) throw new AssertionError();
        System.out.println("Guest network reports passed");
    }
}
