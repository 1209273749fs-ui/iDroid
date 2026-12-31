// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashSet;
import java.util.Set;

/**
 * Whether a process has ended for certain. What cannot be read says nothing: a process that is
 * there is taken to run until it is seen to be gone, a zombie or another one with its number.
 */
final class ProcessEnd {
    private ProcessEnd() { }

    /** `born`: its start time, below 0 where that could not be read. */
    static boolean ended(File proc, int pid, long born) {
        File dir = new File(proc, Integer.toString(pid));
        String stat;
        try {
            stat = new String(Files.readAllBytes(new File(dir, "stat").toPath()), StandardCharsets.ISO_8859_1);
        } catch (IOException | RuntimeException e) {
            return Files.notExists(dir.toPath());  // (false where even that is not known)
        }
        int paren = stat.lastIndexOf(')');
        if (paren < 0 || paren + 2 >= stat.length()) return false;
        String[] fields = stat.substring(paren + 2).trim().split("\\s+");
        if (born >= 0 && fields.length > 19 && !fields[19].equals(Long.toString(born))) return true;
        // A zombie holds no file, and only waits for its parent. But one whose first thread alone
        // has ended looks the same, and the other threads go on.
        if ("ZXx".indexOf(fields[0].charAt(0)) < 0) return false;
        String[] threads = new File(dir, "task").list();
        return threads == null ? Files.notExists(dir.toPath()) : threads.length <= 1;
    }

    /** What is left of a system that was to end. */
    static final class Left {
        final Set<String> killed = new HashSet<>();  // the kernel took the kill, and they are there still
        boolean unknown;  // a process may be there that was not seen or not killed

        boolean any() { return unknown || !killed.isEmpty(); }

        void add(int pid, long born) {
            if (born < 0) unknown = true;
            else killed.add(pid + ":" + born);
        }

        /**
         * Whether a boot may go on beside them. Killed processes run none of their own code again,
         * held in the kernel as they are (frozen, or waiting for the disk); that holds for the very
         * ones that a boot was refused for before, and for nothing that is not known.
         */
        boolean harmless(Set<String> refusedFor) {
            return !unknown && refusedFor.containsAll(killed);
        }
    }
}
