// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.SeekableByteChannel;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.StandardOpenOption;
import java.util.Arrays;
import java.util.LinkedHashSet;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** On-demand Duo account diagnostics. No previous boot, raw log excerpts or account data. */
final class AccountReport {
    private static final int LIMIT = 2 * 1024 * 1024;
    private static final Pattern EVENT = Pattern.compile(
            "ikernel: account error in (?:akd|adid|appleaccountd|accountsd|mobileactivationd): "
            + "([a-zA-Z0-9._-]{1,64}) (-[0-9]{1,5})");

    // Only return fixed labels and known negative error numbers. A guest can write arbitrary
    // stderr, so never display the line, an arbitrary domain or a user-supplied number.
    private static String known(String domain, String code) {
        switch (code) {
            case "-1": return domain.contains("MobileActivation") ? "MobileActivation -1" : null;
            case "-2": case "-3": return domain.contains("CryptoTokenKit") ? "CryptoTokenKit " + code : null;
            case "-25300": case "-26275": case "-26276":
                return domain.contains("NSOSStatus") ? "NSOSStatus " + code : null;
            case "-7097":
                return domain.equals("AKAuthenticationError") ? "AuthKit -7097" : null;
            case "-45059": case "-43004":
                return domain.contains("AKUnderlyingADIErrors") ? "ADI " + code : null;
            case "-8001": case "-8004": case "-8007": case "-8025":
                return domain.contains("AKAnisetteError") ? "Anisette " + code : null;
            case "-22410":
                return domain.contains("AKAuthenticationServerError") ? "AuthKit -22410" : null;
            default: return null;
        }
    }

    // Called on the UI thread only after a successful read. Keep just the
    // allowlisted labels from the first check, never a log or account data.
    static final class Comparison {
        private int boot;
        private Set<String> first;

        // null = first check, empty = no new labels. Reopening the dialog
        // must not replace the reference set during the same boot.
        String added(int generation, String codes) {
            Set<String> current = new LinkedHashSet<>(Arrays.asList(codes.split("\n")));
            current.remove("");
            if (first == null || generation != boot) {
                boot = generation;
                first = current;
                return null;
            }
            current.removeAll(first);
            return String.join("\n", current);
        }
    }

    static String read(File home) throws IOException {
        File file = new File(home, "ikernel.log");
        if (!Files.isRegularFile(file.toPath(), LinkOption.NOFOLLOW_LINKS)) throw new IOException();
        Set<String> results = new LinkedHashSet<>();
        try (SeekableByteChannel in = Files.newByteChannel(file.toPath(),
                StandardOpenOption.READ, LinkOption.NOFOLLOW_LINKS)) {
            long size = in.size();
            int n = (int) Math.min(size, LIMIT);
            byte[] tail = new byte[n];
            in.position(size - n);
            ByteBuffer bytes = ByteBuffer.wrap(tail);
            while (bytes.hasRemaining()) if (in.read(bytes) <= 0) throw new IOException();
            int start = size > n ? -1 : 0;
            for (int i = 0; i < n; ++i) {
                if (tail[i] != '\n') continue;
                if (start >= 0 && i - start <= 160 && tail[start] == 'i') {
                    Matcher m = EVENT.matcher(new String(tail, start, i - start, StandardCharsets.US_ASCII));
                    if (m.matches()) {
                        String entry = known(m.group(1), m.group(2));
                        if (entry != null) results.add(entry);
                    }
                }
                start = i + 1;
            }
        }
        return String.join("\n", results);
    }
}
