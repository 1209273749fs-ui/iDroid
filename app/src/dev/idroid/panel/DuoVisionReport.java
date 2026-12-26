// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Check the two ARKit workarounds on the installed volume at export time only.
 * Report presence and known boolean values, never the contents of guest files. */
final class DuoVisionReport {
    private DuoVisionReport() {}

    private static final Pattern PLANE_ML = Pattern.compile(
            "<key>com\\.apple\\.arkit\\.planeEstimation\\.mlOnANEDevices</key>\\s*<(true|false)\\s*/>");

    private static String read(File f, int limit) {
        try (RandomAccessFile in = new RandomAccessFile(f, "r")) {
            long size = in.length();
            if (size <= 0 || size > limit) return "";
            byte[] bytes = new byte[(int) size];
            in.readFully(bytes);
            return new String(bytes, StandardCharsets.ISO_8859_1);
        } catch (IOException | SecurityException e) {
            return "";
        }
    }

    static String describe(File root) {
        String registry = read(new File(root, "System/Library/Caches/idroid/registry.bin"), 4 << 20);
        // OSSerializeBinary symbol tag, including length. Avoid matching plane-type.
        String ane = !registry.startsWith("\u00d3\0\0\0") ? "unknown"
                : registry.contains("\011\000\000\010ane-type\0") ? "present" : "absent";
        String prefs = read(new File(root,
                "private/var/Managed Preferences/mobile/.GlobalPreferences.plist"), 128 << 10);
        Matcher match = PLANE_ML.matcher(prefs);
        String ml = match.find() ? match.group(1) : prefs.contains("<dict>") ? "unset" : "unknown";
        return "registry ane-type marker=" + ane + "\nmanaged planeEstimation.mlOnANEDevices=" + ml + "\n";
    }
}
