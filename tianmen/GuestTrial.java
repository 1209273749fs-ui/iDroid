// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.concurrent.TimeUnit;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

// Only the self-contained Mach-O files from this build. No firmware mount,
// external executable selection, shared storage or existing guest directory.
final class GuestTrial {
    private static void extract(ZipFile apk, String asset, Path target) throws IOException {
        ZipEntry e = apk.getEntry("assets/trial/" + asset);
        if (e == null || e.getSize() != 16384) throw new IOException("bad fixture");
        Files.createDirectories(target.getParent());
        try (InputStream stream = apk.getInputStream(e)) {
            if (Files.copy(stream, target) != 16384) throw new IOException("short fixture");
        }
    }

    static boolean await(Process child, int status) {
        boolean interrupted = false;
        try {
            if (child.waitFor(10, TimeUnit.SECONDS)) return child.exitValue() == status;
        } catch (InterruptedException ex) {
            interrupted = true;
        }
        try { child.destroyForcibly(); }
        catch (RuntimeException ignored) { /* Still await exit before cleanup. */ }
        for (;;) {
            try {
                child.waitFor();
                break;
            } catch (InterruptedException ex) {
                interrupted = true;
            }
        }
        if (interrupted) Thread.currentThread().interrupt();
        return false;
    }

    static boolean run(File parent, File kernel, File apkFile) throws IOException {
        Path base = Files.createTempDirectory(parent.toPath(), "guest-");
        try (ZipFile apk = new ZipFile(apkFile)) {
            Path root = base.resolve("root");
            Path scratch = Files.createDirectory(base.resolve("scratch"));
            extract(apk, "dyld", root.resolve("usr/lib/dyld"));
            extract(apk, "cache", root.resolve("System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e"));
            for (int status : new int[]{42, 73}) {
                String name = "hello" + status;
                extract(apk, name, root.resolve(name));
                ProcessBuilder pb = new ProcessBuilder(kernel.getAbsolutePath(),
                        "--root", root.toString(), "--scratch", scratch.toString(), "/" + name);
                pb.directory(base.toFile());
                pb.environment().clear();
                pb.redirectErrorStream(true).redirectOutput(new File("/dev/null"));
                if (Thread.currentThread().isInterrupted() || !await(pb.start(), status))
                    return false;
            }
            return true;
        } finally {
            // The generated directory is private. Never descend through links.
            Files.walkFileTree(base, new java.nio.file.SimpleFileVisitor<Path>() {
                @Override public java.nio.file.FileVisitResult visitFile(Path p,
                        java.nio.file.attribute.BasicFileAttributes a) throws IOException {
                    Files.delete(p);
                    return java.nio.file.FileVisitResult.CONTINUE;
                }
                @Override public java.nio.file.FileVisitResult postVisitDirectory(Path p,
                        IOException error) throws IOException {
                    if (error != null) throw error;
                    Files.delete(p);
                    return java.nio.file.FileVisitResult.CONTINUE;
                }
            });
        }
    }
}
