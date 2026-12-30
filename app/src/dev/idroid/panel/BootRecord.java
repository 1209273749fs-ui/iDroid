// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;
import java.util.function.Predicate;

/**
 * What a boot left for later app processes, which have no handle on it: the version of the app it
 * is from and the socket of its GPU's host. iOS can outlive both. An app that is force-stopped or
 * replaced may lose the host alone: iOS then goes on, answers the panel and draws nothing, so an
 * app that took it for running showed a black screen until something else ended it.
 */
final class BootRecord {
    static final String NAME = "ikernel.boot";
    private static final String HOST_PREFIX = "@dev.idroid.panel.gpu.";

    private BootRecord() { }

    /** The socket of this app's own GPU host in ikernel's command line, or "" for none. */
    static String host(List<String> cmd) {
        for (int i = cmd.size() - 2; i >= 0; i--)
            if ("--gpu".equals(cmd.get(i)))
                return cmd.get(i + 1).startsWith(HOST_PREFIX) ? cmd.get(i + 1) : "";
        return "";
    }

    static void write(File home, long version, String host) throws IOException {
        Files.write(new File(home, NAME).toPath(),
                (version + "\n" + host + "\n").getBytes(StandardCharsets.UTF_8));
    }

    /**
     * Why the system that answers the panel is not one to go on with, or null to keep it.
     * `sameVersion`: it has to be from this version of the app, and one that left no record is not.
     */
    static String unusable(File home, long version, boolean sameVersion, Predicate<String> gone) {
        List<String> lines;
        try {
            lines = Files.readAllLines(new File(home, NAME).toPath(), StandardCharsets.UTF_8);
        } catch (IOException e) {
            return sameVersion ? "it left no record" : null;
        }
        if (sameVersion && (lines.isEmpty() || !lines.get(0).equals(Long.toString(version))))
            return "another version of the app booted it";
        String host = lines.size() > 1 ? lines.get(1) : "";
        return !host.isEmpty() && gone.test(host) ? "its GPU's host is gone" : null;
    }
}
