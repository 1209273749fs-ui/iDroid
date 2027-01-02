// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.util.function.BooleanSupplier;

/** Duo: a late LaunchServices rebuild can discard bootstrap registrations
 * after the daemon has already performed its normal launch-time scan. */
final class DuoRegistry {
    private static final String PREFIX = "com.apple.LaunchServices-";
    private final File regular, system;
    private final long initialSize, initialSystemTime;
    private long pendingSize, pendingTime, pendingBase;
    private boolean attempted;
    private int checks;

    private DuoRegistry(File file, File base) {
        regular = file;
        system = base;
        initialSize = regular.length();
        initialSystemTime = system.lastModified();
    }

    static DuoRegistry find(File root) throws IOException {
        File parent = new File(root, "private/var/mobile/Containers/Data/InternalDaemon");
        if (!parent.getAbsoluteFile().equals(parent.getCanonicalFile())) return null;
        File[] dirs = parent.listFiles();
        if (dirs == null) return null;
        DuoRegistry found = null;
        for (File dir : dirs) {
            File cache = new File(dir, "Library/Caches");
            if (!cache.getAbsoluteFile().equals(cache.getCanonicalFile())) continue;
            File[] files = cache.listFiles((d, n) -> n.startsWith(PREFIX) && n.endsWith(".csstore"));
            if (files == null) continue;
            for (File file : files) {
                File base = new File(cache, "SystemDataOnly-" + file.getName());
                if (!file.isFile() || !base.isFile() || !file.equals(file.getCanonicalFile())
                        || !base.equals(base.getCanonicalFile())) continue;
                if (found != null) return null;
                found = new DuoRegistry(file, base);
            }
        }
        return found;
    }

    // Ignore ordinary database replacement, incomplete writes and clock rollback.
    // Two matching polls avoid dispatching while the changed store is being written.
    boolean due() {
        long size = regular.length(), stamp = regular.lastModified(), base = system.lastModified();
        if (attempted || size <= 0 || size >= initialSize || initialSystemTime <= 0
                || base <= initialSystemTime || stamp < base || system.length() == 0) {
            pendingSize = 0;
            return false;
        }
        boolean stable = pendingSize == size && pendingTime == stamp && pendingBase == base;
        pendingBase = base;
        pendingSize = size;
        pendingTime = stamp;
        return stable;
    }

    interface Service {
        boolean idle() throws IOException;
        void refresh() throws IOException;
    }

    boolean poll(BooleanSupplier current, Service service) throws IOException {
        if (!current.getAsBoolean() || attempted) return false;
        if (checks >= 3) return false;
        if (!due()) return true;
        ++checks;
        if (service.idle() && due() && current.getAsBoolean()) {
            attempted = true; // Even a lost reply may have committed the request.
            service.refresh();
            return false;
        }
        return true;
    }

    static void watch(File root, BooleanSupplier current) {
        Thread worker = new Thread(() -> {
            try {
                if (!current.getAsBoolean()) return;
                DaemonClient.BootstrapInfo original = DaemonClient.readLocalBootstrap(root);
                if (original == null || !original.isCompleted()) return;
                DuoRegistry registry = find(root.getCanonicalFile());
                if (registry == null) return;
                DaemonClient client = DaemonClient.forRoot(root);
                Service service = new Service() {
                    public boolean idle() throws IOException {
                        if (!"idle".equals(client.bootstrapStatus(1500).phase)) return false;
                        DaemonClient.BootstrapInfo now = DaemonClient.readLocalBootstrap(root);
                        return now != null && original.jbroot.equals(now.jbroot);
                    }
                    public void refresh() throws IOException {
                        // The daemon resolves the installed bootstrap. Never supply a
                        // directory, edit SpringBoard files or retain application IDs.
                        Object added = client.call("apps.refresh", null, 8000).get("registered");
                        android.util.Log.i("iDroid", "Duo registration refresh: "
                                + (added instanceof java.util.List ? ((java.util.List<?>) added).size() : -1));
                    }
                };
                long deadline = android.os.SystemClock.elapsedRealtime() + 120000;
                BooleanSupplier active = () -> current.getAsBoolean()
                        && android.os.SystemClock.elapsedRealtime() < deadline;
                while (registry.poll(active, service))
                    Thread.sleep(1000);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            } catch (IOException | RuntimeException e) {
                android.util.Log.w("iDroid", "Duo registration check unavailable");
            }
        }, "Duo registry");
        worker.setDaemon(true);
        worker.start();
    }
}
