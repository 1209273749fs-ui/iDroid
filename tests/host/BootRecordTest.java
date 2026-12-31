// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.nio.file.Files;
import java.util.Arrays;

public final class BootRecordTest {
    private static void check(boolean ok, String what) {
        if (!ok) throw new AssertionError(what);
    }

    public static void main(String[] args) throws Exception {
        String host = "@dev.idroid.panel.gpu.one";
        check(BootRecord.host(Arrays.asList("ikernel", "--gpu", host, "/sbin/launchd")).equals(host), "host");
        check(BootRecord.host(Arrays.asList("ikernel", "--gpu", host, "--gpu", "/tmp/mine")).isEmpty(), "own host");
        check(BootRecord.host(Arrays.asList("ikernel", "--gpu")).isEmpty(), "no value");

        String app = "dev.idroid.panel", stop = "stop dev.idroid.panel due to from process:20559";
        check(BootRecord.forceStop(10, stop, app) && BootRecord.forceStop(10, "[FORCE STOP] " + stop, app), "stopped");
        check(!BootRecord.forceStop(10, "[REMOVE TASK] remove task", app), "swiped away");
        check(!BootRecord.forceStop(16, "stop dev.idroid.panel due to killDueToPackageUpdate", app), "updated");
        check(!BootRecord.forceStop(10, null, app) && !BootRecord.forceStop(2, "", app), "other ends");

        File home = Files.createTempDirectory("boot-record").toFile();
        check(BootRecord.unusable(home, 5, true, h -> false) != null, "no record, this version wanted");
        check(BootRecord.unusable(home, 5, false, h -> true) == null, "no record, any version");
        BootRecord.write(home, 5, host);
        check(BootRecord.unusable(home, 5, true, h -> false) == null, "runs");
        check(BootRecord.unusable(home, 5, false, host::equals) != null, "host gone");
        check(BootRecord.unusable(home, 6, true, h -> false) != null, "older version");
        check(BootRecord.unusable(home, 6, false, h -> false) == null, "older version kept");
        BootRecord.write(home, 5, "");
        check(BootRecord.unusable(home, 5, true, h -> true) == null, "CPU rendering has no host");
        check(BootRecord.recordedHost(home).isEmpty(), "no host recorded");
        BootRecord.write(home, 5, host);
        check(BootRecord.recordedHost(home).equals(host), "host recorded");
        Files.write(new File(home, BootRecord.NAME).toPath(), new byte[0]);
        check("its record is damaged".equals(BootRecord.unusable(home, 5, true, h -> false)), "damaged");
        Files.delete(new File(home, BootRecord.NAME).toPath());
        Files.createDirectory(new File(home, BootRecord.NAME).toPath());
        check(BootRecord.unusable(home, 5, true, h -> true) == null, "unreadable is no evidence");
        Files.delete(new File(home, BootRecord.NAME).toPath());
        Files.delete(home.toPath());
        System.out.println("BootRecordTest: ok");
    }
}
