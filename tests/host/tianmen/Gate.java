// SPDX-License-Identifier: GPL-3.0-or-later
// Independent shell fixture, never packaged. Exercise the APK's actual JNI
// exports using an empty shell-owned directory and a synthetic BufferQueue.
package dev.tianmen.duo.lab;

import android.graphics.SurfaceTexture;
import android.view.Surface;
import android.system.Os;

public final class Gate {
    private static native int claim(String path);
    private static native void release(int fd);
    private static native long extent(Surface surface);

    private static native boolean checkKernel(int lock, String root, String binary);

    public static void main(String[] args) throws Exception {
        System.load(args[0]);
        int first = claim(args[1]);
        if (first < 0 || claim(args[1]) >= 0 || claim(args[2]) >= 0)
            throw new AssertionError("root isolation");
        // Optional real-kernel refusal test. Only use a new, empty root in
        // this fixture's private scratch directory. Never boot a guest here.
        if (args.length == 4) {
            java.io.File blank = new java.io.File(args[1]).getCanonicalFile();
            if (!blank.getName().equals("blank") || blank.list().length != 0 ||
                !blank.getParentFile().equals(new java.io.File(".").getCanonicalFile()))
                throw new AssertionError("expected empty local fixture");
            Process kernel = new ProcessBuilder(args[3], "--root", blank.getPath(), "/sbin/launchd")
                    .redirectErrorStream(true).start();
            try {
                if (!kernel.waitFor(12, java.util.concurrent.TimeUnit.SECONDS))
                    throw new AssertionError("kernel timeout");
                boolean refused = false;
                try (java.io.BufferedReader in = new java.io.BufferedReader(
                        new java.io.InputStreamReader(kernel.getInputStream()))) {
                    for (String line; (line = in.readLine()) != null; )
                        if (line.contains("not starting another")) refused = true;
                }
                if (kernel.exitValue() != 3 || !refused || blank.list().length != 0)
                    throw new AssertionError("kernel did not refuse held root");
                System.out.println("Tianmen JNI: ikernel refused the occupied root before writing");
            } finally {
                kernel.destroyForcibly();
            }
        }
        if (args.length == 5) {
            if (!"lab".equals(args[4]) || checkKernel(first, args[1], args[3]+".missing") ||
                    checkKernel(first, args[2], args[3]) || claim(args[1]) >= 0 ||
                    !checkKernel(first, args[1], args[3]) || claim(args[1]) >= 0)
                throw new AssertionError("kernel receipt or rollback");
            System.out.println("JNI spawn: missing executable, alias refusal, receipt and rollback OK");
        }
        release(first);
        int reopened = claim(args[1]);
        if (reopened < 0) throw new AssertionError("reopen");
        release(reopened);
        String probe = java.nio.file.Files.createTempDirectory(
                java.nio.file.Paths.get(args[1]), "sibling").toString();
        for (String suffix : new String[]{".in-use", ".in-use.turn"}) {
            String path = probe + suffix;
            new java.io.File(path).delete();
            Os.symlink(args[1], path);
            if (claim(probe) >= 0) throw new AssertionError("unsafe sibling lock");
            Os.remove(path);
            int retry = claim(probe);
            if (retry < 0) throw new AssertionError("lock recovery");
            release(retry);
        }
        Os.remove(probe + ".in-use");
        Os.remove(probe + ".in-use.turn");
        Os.remove(probe);
        SurfaceTexture queue = new SurfaceTexture(false);
        Surface surface = new Surface(queue);
        try {
            for (int[] size : new int[][]{{2364,1672},{1672,2364},{1080,2400},{1,1}}) {
                queue.setDefaultBufferSize(size[0], size[1]);
                long got = extent(surface);
                if ((got >>> 32) != size[0] || (int)got != size[1])
                    throw new AssertionError("extent");
            }
        } finally {
            surface.release();
            queue.release();
        }
        System.out.println("Tianmen JNI: contention, symlink, reopen and 4 window extents OK");
    }
}
